// slowphaseOS Lab: number display, calculator, element helpers, molar mass, conversions, solvers.
#include "lab_core.h"
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace lab {

// ============================================================ number display

static void stripZeros(char *s) {
    if (!strchr(s, '.')) return;
    size_t n = strlen(s);
    while (n && s[n - 1] == '0') s[--n] = 0;
    if (n && s[n - 1] == '.') s[--n] = 0;
}

static std::string scientific(double v) {
    int ex = (int)floor(log10(fabs(v)));
    double m = v / pow(10.0, ex);
    if (fabs(m) >= 9.995) { m /= 10; ++ex; } // 9.999 would print as 10.00
    char buf[48];
    snprintf(buf, sizeof(buf), "%.2f x10^%d", m, ex);
    return buf;
}

std::string fmt(double v, int maxChars) {
    if (!std::isfinite(v)) return "Error";
    if (v == 0) return "0";
    const double a = fabs(v);
    int decimals = 3;
    const int mag = (int)floor(log10(a));
    if (mag < -1) {
        const int need = -mag + 1; // two significant figures
        if (need > decimals) decimals = need;
    }
    if (decimals > 40 || a >= 1e30) return scientific(v);
    char buf[128];
    snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    stripZeros(buf);
    if (!strcmp(buf, "-0")) return "0";
    if ((int)strlen(buf) > maxChars) return scientific(v);
    return buf;
}

// ============================================================ calculator

namespace {
struct Parser {
    const std::string &s;
    size_t i = 0;
    bool degrees;
    double ans;
    std::string err;

    Parser(const std::string &text, bool deg, double a) : s(text), degrees(deg), ans(a) {}

    void space() { while (i < s.size() && s[i] == ' ') ++i; }
    bool fail(const char *e) { if (err.empty()) err = e; return false; }
    bool at(char c) { space(); return i < s.size() && s[i] == c; }

    // identifier at i (letters only), without consuming
    std::string peekName() {
        space();
        size_t j = i;
        while (j < s.size() && isalpha((unsigned char)s[j])) ++j;
        return s.substr(i, j - i);
    }

    bool timesWord() { // a lone "x" used as "times" (also catches 2x10^5)
        std::string n = peekName();
        return n == "x" || n == "X";
    }

    bool expr(double &out) {
        if (!term(out)) return false;
        for (;;) {
            if (at('+')) { ++i; double r; if (!term(r)) return false; out += r; }
            else if (at('-')) { ++i; double r; if (!term(r)) return false; out -= r; }
            else return true;
        }
    }

    bool term(double &out) {
        if (!unary(out)) return false;
        for (;;) {
            space();
            if (at('*')) { ++i; double r; if (!unary(r)) return false; out *= r; }
            else if (at('/')) {
                ++i; double r; if (!unary(r)) return false;
                if (r == 0) return fail("Can't divide by 0");
                out /= r;
            } else if (timesWord()) { ++i; double r; if (!unary(r)) return false; out *= r; }
            else if (i < s.size() && (s[i] == '(' || isalpha((unsigned char)s[i]) || isdigit((unsigned char)s[i]) || s[i] == '.')) {
                double r; if (!power(r)) return false; out *= r; // implicit: 2pi, 3(4), (2)(3)
            } else return true;
        }
    }

    bool unary(double &out) {
        if (at('-')) { ++i; if (!unary(out)) return false; out = -out; return true; }
        if (at('+')) { ++i; return unary(out); }
        return power(out);
    }

    bool power(double &out) {
        if (!postfix(out)) return false;
        if (at('^')) {
            ++i;
            double r;
            if (!unary(r)) return false; // right-associative, allows 2^-3
            out = pow(out, r);
            if (!std::isfinite(out)) return fail("Math error");
        }
        return true;
    }

    bool postfix(double &out) {
        if (!primary(out)) return false;
        while (at('!')) {
            ++i;
            if (out < 0 || out != floor(out) || out > 170) return fail("Math error");
            out = tgamma(out + 1);
        }
        return true;
    }

    bool numberLit(double &out) {
        space();
        size_t j = i;
        bool digits = false;
        while (j < s.size() && isdigit((unsigned char)s[j])) { ++j; digits = true; }
        if (j < s.size() && s[j] == '.') { ++j; while (j < s.size() && isdigit((unsigned char)s[j])) { ++j; digits = true; } }
        if (!digits) return fail("Syntax error");
        // exponent: e5, E-3 (only when digits follow, so "2e" stays 2 x e)
        if (j < s.size() && (s[j] == 'e' || s[j] == 'E')) {
            size_t k = j + 1;
            if (k < s.size() && (s[k] == '+' || s[k] == '-')) ++k;
            if (k < s.size() && isdigit((unsigned char)s[k])) { j = k; while (j < s.size() && isdigit((unsigned char)s[j])) ++j; }
        }
        out = strtod(s.substr(i, j - i).c_str(), nullptr);
        i = j;
        return true;
    }

    double toRad(double x) { return degrees ? x * M_PI / 180.0 : x; }
    double fromRad(double x) { return degrees ? x * 180.0 / M_PI : x; }
    static double snap(double x) { return fabs(x) < 1e-12 ? 0 : x; } // sin(180) = 0, not 1.2e-16

    bool primary(double &out) {
        space();
        if (i >= s.size()) return fail("Syntax error");
        if (s[i] == '(') {
            ++i;
            if (!expr(out)) return false;
            if (!at(')')) return fail("Missing )");
            ++i;
            return true;
        }
        if (isdigit((unsigned char)s[i]) || s[i] == '.') return numberLit(out);
        if (isalpha((unsigned char)s[i])) {
            std::string n = peekName();
            for (auto &c : n) c = (char)tolower((unsigned char)c);
            i += n.size();
            if (n == "pi") { out = M_PI; return true; }
            if (n == "e") { out = M_E; return true; }
            if (n == "ans") { out = ans; return true; }
            static const char *fns[] = {"sin", "cos", "tan", "asin", "acos", "atan", "arcsin", "arccos", "arctan",
                                        "sqrt", "cbrt", "ln", "log", "exp", "abs"};
            bool known = false;
            for (const char *f : fns) if (n == f) known = true;
            if (!known) return fail("Unknown name");
            double x;
            if (at('(')) {
                ++i;
                if (!expr(x)) return false;
                if (!at(')')) return fail("Missing )");
                ++i;
            } else if (!power(x)) return false; // sin30, sqrt 2
            if (n == "sin") out = snap(sin(toRad(x)));
            else if (n == "cos") out = snap(cos(toRad(x)));
            else if (n == "tan") {
                if (snap(cos(toRad(x))) == 0) return fail("Math error");
                out = snap(tan(toRad(x)));
            } else if (n == "asin" || n == "arcsin") { if (x < -1 || x > 1) return fail("Math error"); out = fromRad(asin(x)); }
            else if (n == "acos" || n == "arccos") { if (x < -1 || x > 1) return fail("Math error"); out = fromRad(acos(x)); }
            else if (n == "atan" || n == "arctan") out = fromRad(atan(x));
            else if (n == "sqrt") { if (x < 0) return fail("Math error"); out = sqrt(x); }
            else if (n == "cbrt") out = cbrt(x);
            else if (n == "ln") { if (x <= 0) return fail("Math error"); out = log(x); }
            else if (n == "log") { if (x <= 0) return fail("Math error"); out = log10(x); }
            else if (n == "exp") out = exp(x);
            else out = fabs(x);
            if (!std::isfinite(out)) return fail("Math error");
            return true;
        }
        return fail("Syntax error");
    }
};
} // namespace

Eval eval(const std::string &expr, bool degrees, double ans) {
    Eval r;
    Parser p(expr, degrees, ans);
    p.space();
    if (p.i >= expr.size()) { r.error = ""; return r; }
    double v = 0;
    if (!p.expr(v)) { r.error = p.err.empty() ? "Syntax error" : p.err; return r; }
    p.space();
    if (p.i != expr.size()) { r.error = expr[p.i] == ')' ? "Extra )" : "Syntax error"; return r; }
    if (!std::isfinite(v)) { r.error = "Math error"; return r; }
    r.ok = true;
    r.value = v;
    return r;
}

Eval number(const std::string &text) { return eval(text, true, 0); }

// ============================================================ periodic table

double mass(const Element &e) { return e.massTenths / 10.0; }

std::string massText(const Element &e) {
    char b[16];
    if (e.massNumber) snprintf(b, sizeof(b), "[%u]", e.massTenths / 10);
    else if (e.massTenths % 10) snprintf(b, sizeof(b), "%u.%u", e.massTenths / 10, e.massTenths % 10);
    else snprintf(b, sizeof(b), "%u", e.massTenths / 10);
    return b;
}

int period(int z) {
    if (z <= 2) return 1;
    if (z <= 10) return 2;
    if (z <= 18) return 3;
    if (z <= 36) return 4;
    if (z <= 54) return 5;
    if (z <= 86) return 6;
    return 7;
}

int group(int z) {
    static const int start[] = {0, 1, 3, 11, 19, 37, 55, 87};
    const int p = period(z), o = z - start[p];
    if (p == 1) return z == 1 ? 1 : 18;
    if (p <= 3) return o < 2 ? o + 1 : o - 2 + 13;
    if (p <= 5) return o + 1;
    if (o < 2) return o + 1;
    if (o <= 16) return 0;   // La..Lu, Ac..Lr
    return o - 13;           // Hf (o 17) is group 4
}

const char *categoryName(char c) {
    switch (c) {
    case 'a': return "Alkali metal";
    case 'e': return "Alkaline earth metal";
    case 't': return "Transition metal";
    case 'p': return "Post-transition metal";
    case 'm': return "Metalloid";
    case 'n': return "Non-metal";
    case 'h': return "Halogen";
    case 'g': return "Noble gas";
    case 'l': return "Lanthanide";
    case 'c': return "Actinide";
    }
    return "";
}

const char *metalType(char c) {
    if (c == 'm') return "Metalloid";
    if (c == 'n' || c == 'h' || c == 'g') return "Non-metal";
    return "Metal";
}

std::string shells(int z) {
    if (z < 1 || z > 20) return "";
    static const int cap[] = {2, 8, 8, 2};
    std::string s;
    int left = z;
    for (int k = 0; k < 4 && left > 0; ++k) {
        int n = left < cap[k] ? left : cap[k];
        if (!s.empty()) s += ",";
        s += std::to_string(n);
        left -= n;
    }
    return s;
}

const Element *bySymbol(const char *s, size_t len) {
    for (const Element &e : ELEMENTS)
        if (strlen(e.symbol) == len && !strncmp(e.symbol, s, len)) return &e;
    return nullptr;
}

static bool startsWithNoCase(const char *text, const std::string &q) {
    for (size_t k = 0; k < q.size(); ++k) {
        if (!text[k] || tolower((unsigned char)text[k]) != tolower((unsigned char)q[k])) return false;
    }
    return true;
}

bool matches(const Element &e, const std::string &query) {
    std::string q;
    for (char c : query) if (c != ' ') q += c;
    if (q.empty()) return true;
    bool allDigits = true;
    for (char c : q) if (!isdigit((unsigned char)c)) allDigits = false;
    if (allDigits) return std::to_string(e.z).compare(0, q.size(), q) == 0;
    return startsWithNoCase(e.symbol, q) || startsWithNoCase(e.name, q);
}

// ============================================================ molar mass

namespace {
struct FormulaParser {
    const std::string &s;
    size_t i = 0;
    std::string err;
    explicit FormulaParser(const std::string &t) : s(t) {}

    int count() { // optional whole number; 1 when absent
        int n = 0;
        bool any = false;
        while (i < s.size() && isdigit((unsigned char)s[i])) { n = n * 10 + (s[i] - '0'); ++i; any = true; if (n > 1000) break; }
        return any ? n : 1;
    }

    // a run of elements and bracketed groups, stopping at ')' ']' '.' '*' ' ' or the end
    bool group(std::vector<Part> &out) {
        bool any = false;
        while (i < s.size()) {
            char c = s[i];
            if (c == '(' || c == '[') {
                const char close = c == '(' ? ')' : ']';
                ++i;
                std::vector<Part> inner;
                if (!group(inner)) return false;
                if (i >= s.size() || s[i] != close) { err = "Missing bracket"; return false; }
                ++i;
                int n = count();
                for (auto &p : inner) { p.count *= n; out.push_back(p); }
                any = true;
            } else if (isupper((unsigned char)c)) {
                size_t len = 1;
                if (i + 1 < s.size() && islower((unsigned char)s[i + 1])) len = 2;
                const Element *e = bySymbol(s.c_str() + i, len);
                if (!e && len == 2) { len = 1; e = bySymbol(s.c_str() + i, 1); }
                if (!e) { err = "Unknown element " + s.substr(i, len); return false; }
                i += len;
                out.push_back({e->z, (double)count()});
                any = true;
            } else if (islower((unsigned char)c)) {
                err = "Symbols start with a capital";
                return false;
            } else break;
        }
        if (!any) { err = "Empty formula"; return false; }
        return true;
    }

    bool all(std::vector<Part> &out) {
        for (;;) {
            while (i < s.size() && s[i] == ' ') ++i;
            int lead = 1;
            if (i < s.size() && isdigit((unsigned char)s[i])) lead = count(); // 5H2O after the dot
            std::vector<Part> unit;
            if (!group(unit)) return false;
            for (auto &p : unit) { p.count *= lead; out.push_back(p); }
            while (i < s.size() && s[i] == ' ') ++i;
            if (i >= s.size()) return true;
            if (s[i] == '.' || s[i] == '*') { ++i; continue; }
            if (s[i] == ')' || s[i] == ']') { err = "Extra bracket"; return false; }
            err = "Can't read the formula";
            return false;
        }
    }
};
} // namespace

bool molarMass(const std::string &formula, double &grams, std::vector<Part> &parts, std::string &error) {
    parts.clear();
    grams = 0;
    FormulaParser p(formula);
    std::vector<Part> raw;
    if (!p.all(raw)) { error = p.err; return false; }
    // combine repeats, keeping first-seen order (CH3COOH -> C 2, H 4, O 2)
    for (const Part &r : raw) {
        bool merged = false;
        for (Part &q : parts) if (q.z == r.z) { q.count += r.count; merged = true; break; }
        if (!merged) parts.push_back(r);
    }
    for (const Part &q : parts) grams += q.count * mass(ELEMENTS[q.z - 1]);
    error.clear();
    return true;
}

// ============================================================ conversions

static const Unit U_LENGTH[] = {{"nm", 1e-9}, {"um", 1e-6}, {"mm", 1e-3}, {"cm", 1e-2}, {"m", 1}, {"km", 1e3}};
static const Unit U_TEMP[] = {{"C", 0}, {"K", 0}, {"F", 0}};
static const Unit U_PRESSURE[] = {{"Pa", 1}, {"hPa", 100}, {"kPa", 1000}, {"bar", 1e5}, {"atm", 101325}, {"mmHg", 133.322}};
static const Unit U_ENERGY[] = {{"J", 1}, {"kJ", 1e3}, {"MJ", 1e6}, {"cal", 4.184}, {"kcal (Cal)", 4184}, {"kWh", 3.6e6}, {"eV", 1.602e-19}};
static const Unit U_SPEED[] = {{"m/s", 1}, {"km/h", 1 / 3.6}, {"cm/s", 0.01}, {"mph", 0.44704}, {"knot", 0.514444}};
static const Unit U_MASS[] = {{"mg", 1e-3}, {"g", 1}, {"kg", 1e3}, {"t (tonne)", 1e6}};
static const Unit U_VOLUME[] = {{"mL", 1e-3}, {"cm3", 1e-3}, {"L", 1}, {"dm3", 1}, {"kL", 1e3}, {"m3", 1e3}};
static const Unit U_DENSITY[] = {{"g/mL", 1}, {"g/cm3", 1}, {"kg/L", 1}, {"g/L", 1e-3}, {"kg/m3", 1e-3}};
static const Unit U_TIME[] = {{"ms", 1e-3}, {"s", 1}, {"min", 60}, {"h", 3600}, {"day", 86400}};

const Category CATEGORIES[] = {
    {"Length", U_LENGTH, 6, false},
    {"Temperature", U_TEMP, 3, true},
    {"Pressure", U_PRESSURE, 6, false},
    {"Energy", U_ENERGY, 7, false},
    {"Speed", U_SPEED, 5, false},
    {"Mass", U_MASS, 4, false},
    {"Volume", U_VOLUME, 6, false},
    {"Density", U_DENSITY, 5, false},
    {"Time", U_TIME, 5, false},
};
const int CATEGORY_COUNT = sizeof(CATEGORIES) / sizeof(CATEGORIES[0]);

double toBase(const Category &c, int u, double v) {
    if (!c.temperature) return v * c.units[u].factor;
    if (u == 1) return v - 273.15;        // K -> C
    if (u == 2) return (v - 32) * 5 / 9;  // F -> C
    return v;
}

double fromBase(const Category &c, int u, double b) {
    if (!c.temperature) return b / c.units[u].factor;
    if (u == 1) return b + 273.15;
    if (u == 2) return b * 9 / 5 + 32;
    return b;
}

// ============================================================ solvers

namespace {
// a = b / c   (indices: 0 a, 1 b, 2 c)
int divide3(double *v, const bool *k) {
    if (!k[0] && k[1] && k[2]) { if (v[2] == 0) return -2; v[0] = v[1] / v[2]; return 0; }
    if (k[0] && !k[1] && k[2]) { v[1] = v[0] * v[2]; return 1; }
    if (k[0] && k[1] && !k[2]) { if (v[0] == 0) return -2; v[2] = v[1] / v[0]; return 2; }
    return -1;
}
// a = b * c
int times3(double *v, const bool *k) {
    if (!k[0] && k[1] && k[2]) { v[0] = v[1] * v[2]; return 0; }
    if (k[0] && !k[1] && k[2]) { if (v[2] == 0) return -2; v[1] = v[0] / v[2]; return 1; }
    if (k[0] && k[1] && !k[2]) { if (v[1] == 0) return -2; v[2] = v[0] / v[1]; return 2; }
    return -1;
}
// a * b = c * d
int dilution(double *v, const bool *k) {
    int missing = -1, n = 0;
    for (int i = 0; i < 4; ++i) if (!k[i]) { missing = i; ++n; }
    if (n != 1) return -1;
    const int pair = missing ^ 1;           // its partner on the same side
    const int o1 = missing < 2 ? 2 : 0, o2 = o1 + 1;
    if (v[pair] == 0) return -2;
    v[missing] = v[o1] * v[o2] / v[pair];
    return missing;
}
// Ek = 1/2 m v^2   (0 Ek, 1 m, 2 v)
int kinetic(double *v, const bool *k) {
    if (!k[0] && k[1] && k[2]) { v[0] = 0.5 * v[1] * v[2] * v[2]; return 0; }
    if (k[0] && !k[1] && k[2]) { if (v[2] == 0) return -2; v[1] = 2 * v[0] / (v[2] * v[2]); return 1; }
    if (k[0] && k[1] && !k[2]) { if (v[1] <= 0 || v[0] < 0) return -2; v[2] = sqrt(2 * v[0] / v[1]); return 2; }
    return -1;
}
// Ep = m g h   (0 Ep, 1 m, 2 g, 3 h)
int gpe(double *v, const bool *k) {
    int missing = -1, n = 0;
    for (int i = 0; i < 4; ++i) if (!k[i]) { missing = i; ++n; }
    if (n != 1) return -1;
    if (missing == 0) { v[0] = v[1] * v[2] * v[3]; return 0; }
    double other = 1;
    for (int i = 1; i < 4; ++i) if (i != missing) other *= v[i];
    if (other == 0) return -2;
    v[missing] = v[0] / other;
    return missing;
}
// c = n / V with V in mL: c = n / (V / 1000)
int concentration(double *v, const bool *k) {
    double w[3] = {v[0], v[1], v[2] / 1000};
    int r = divide3(w, k);
    if (r >= 0) { v[0] = w[0]; v[1] = w[1]; v[2] = w[2] * 1000; }
    return r;
}

const Quantity Q_DENSITY[] = {{"d", "density", "g/mL"}, {"m", "mass", "g"}, {"V", "volume", "mL"}};
const Quantity Q_MOLES[] = {{"n", "amount", "mol"}, {"m", "mass", "g"}, {"M", "molar mass", "g/mol"}};
const Quantity Q_CONC[] = {{"c", "concentration", "mol/L"}, {"n", "amount", "mol"}, {"V", "volume", "mL"}};
const Quantity Q_DILUTION[] = {{"C1", "start conc.", "mol/L"}, {"V1", "start volume", "mL"},
                               {"C2", "final conc.", "mol/L"}, {"V2", "final volume", "mL"}};
const Quantity Q_OHM[] = {{"V", "voltage", "V"}, {"I", "current", "A"}, {"R", "resistance", "ohm"}};
const Quantity Q_POWER[] = {{"P", "power", "W"}, {"V", "voltage", "V"}, {"I", "current", "A"}};
const Quantity Q_MOMENTUM[] = {{"p", "momentum", "kg m/s"}, {"m", "mass", "kg"}, {"v", "velocity", "m/s"}};
const Quantity Q_KINETIC[] = {{"Ek", "kinetic energy", "J"}, {"m", "mass", "kg"}, {"v", "speed", "m/s"}};
const Quantity Q_GPE[] = {{"Ep", "potential energy", "J"}, {"m", "mass", "kg"}, {"g", "gravity", "m/s2"}, {"h", "height", "m"}};
const Quantity Q_SPEED[] = {{"v", "speed", "m/s"}, {"d", "distance", "m"}, {"t", "time", "s"}};
const Quantity Q_FORCE[] = {{"F", "force", "N"}, {"m", "mass", "kg"}, {"a", "acceleration", "m/s2"}};
const Quantity Q_WAVE[] = {{"v", "wave speed", "m/s"}, {"f", "frequency", "Hz"}, {"L", "wavelength", "m"}};
} // namespace

const Solver SOLVERS[] = {
    {"Moles", "n = m / M", Q_MOLES, 3, divide3, "M: use Molar mass for a formula"},
    {"Concentration", "c = n / V", Q_CONC, 3, concentration, "V in mL (converted to L)"},
    {"Dilution", "C1 V1 = C2 V2", Q_DILUTION, 4, dilution, nullptr},
    {"Density", "d = m / V", Q_DENSITY, 3, divide3, "g/mL is the same as g/cm3"},
    {"Ohm's law", "V = I R", Q_OHM, 3, times3, nullptr},
    {"Electrical power", "P = V I", Q_POWER, 3, times3, nullptr},
    {"Momentum", "p = m v", Q_MOMENTUM, 3, times3, nullptr},
    {"Kinetic energy", "Ek = 1/2 m v^2", Q_KINETIC, 3, kinetic, nullptr},
    {"Potential energy", "Ep = m g h", Q_GPE, 4, gpe, "g = 9.8 m/s2 on Earth"},
    {"Speed", "v = d / t", Q_SPEED, 3, divide3, nullptr},
    {"Force", "F = m a", Q_FORCE, 3, times3, nullptr},
    {"Wave speed", "v = f L", Q_WAVE, 3, times3, "L is the wavelength (lambda)"},
};
const int SOLVER_COUNT = sizeof(SOLVERS) / sizeof(SOLVERS[0]);

// ============================================================ helpers

bool parseDuration(const std::string &s, double &seconds) {
    double part[3] = {0, 0, 0};
    int n = 0;
    std::string cur;
    for (size_t k = 0; k <= s.size(); ++k) {
        char c = k < s.size() ? s[k] : ':';
        if (c == ' ') continue;
        if (c == ':') {
            if (cur.empty() || n >= 3) return false;
            char *end = nullptr;
            part[n++] = strtod(cur.c_str(), &end);
            if (*end) return false;
            cur.clear();
        } else if (isdigit((unsigned char)c) || c == '.') cur += c;
        else return false;
    }
    if (n == 1) seconds = part[0];
    else if (n == 2) seconds = part[0] * 60 + part[1];
    else seconds = part[0] * 3600 + part[1] * 60 + part[2];
    return seconds >= 0 && std::isfinite(seconds);
}

std::string clock(double seconds, bool hundredths) {
    if (seconds < 0) seconds = 0;
    long cs = (long)(seconds * 100 + (hundredths ? 0.0001 : 0));
    if (!hundredths) cs = (long)ceil(seconds - 1e-9) * 100; // countdowns show 0:01 until the very end
    const long h = cs / 360000, m = (cs / 6000) % 60, s = (cs / 100) % 60, c = cs % 100;
    char b[24];
    if (hundredths) {
        if (h) snprintf(b, sizeof(b), "%ld:%02ld:%02ld.%02ld", h, m, s, c);
        else snprintf(b, sizeof(b), "%02ld:%02ld.%02ld", m, s, c);
    } else {
        if (h) snprintf(b, sizeof(b), "%ld:%02ld:%02ld", h, m, s);
        else snprintf(b, sizeof(b), "%02ld:%02ld", m, s);
    }
    return b;
}

double percentError(double experimental, double accepted) {
    if (accepted == 0) return NAN;
    return fabs(experimental - accepted) / fabs(accepted) * 100.0;
}

Stats stats(const std::vector<double> &v) {
    Stats s;
    s.n = (int)v.size();
    if (!s.n) return s;
    double sum = 0;
    s.min = s.max = v[0];
    for (double x : v) { sum += x; if (x < s.min) s.min = x; if (x > s.max) s.max = x; }
    s.mean = sum / s.n;
    if (s.n > 1) {
        double ss = 0;
        for (double x : v) ss += (x - s.mean) * (x - s.mean);
        s.sd = sqrt(ss / (s.n - 1));
    }
    return s;
}

} // namespace lab
