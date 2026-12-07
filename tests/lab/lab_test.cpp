// Host test for the slowphaseOS Lab core: number display, calculator, periodic table, molar mass,
// conversions, solvers and helpers. Build: clang++ -std=c++17 -I<lab dir> lab_test.cpp lab_core.cpp lab_elements.cpp
#include "lab_core.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace lab;
static int checks = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } ++checks; } while (0)

static bool near(double a, double b, double tol = 1e-9) { return fabs(a - b) <= tol * (1 + fabs(b)); }
static double ev(const char *s, bool deg = true) { Eval r = eval(s, deg, 0); return r.ok ? r.value : NAN; }

int main() {
    // ---- display: worked examples
    CHECK(fmt(0.584321) == "0.584");
    CHECK(fmt(0.5894) == "0.589");
    CHECK(fmt(0.0042) == "0.0042");
    CHECK(fmt(0.000042) == "0.000042");
    CHECK(fmt(25) == "25");
    CHECK(fmt(0.5) == "0.5");
    CHECK(fmt(12.34567) == "12.346");
    CHECK(fmt(2500000) == "2500000");
    CHECK(fmt(-0.0042) == "-0.0042");
    CHECK(fmt(0.1 + 0.2) == "0.3");
    CHECK(fmt(-0.0000001, 20) == "-0.0000001");
    CHECK(fmt(0) == "0");
    CHECK(fmt(-0.0004, 20) == "-0.0004");
    CHECK(fmt(6.02214076e23) == "6.02 x10^23");      // too long for the screen
    CHECK(fmt(6.62607015e-34) == "6.63 x10^-34");
    CHECK(fmt(9.999e30) == "1.00 x10^31");
    CHECK(fmt(NAN) == "Error");

    // ---- calculator
    CHECK(near(ev("2+3*4"), 14));
    CHECK(near(ev("(2+3)*4"), 20));
    CHECK(near(ev("2^3^2"), 512));            // right-associative
    CHECK(near(ev("-2^2"), -4));
    CHECK(near(ev("2^-1"), 0.5));
    CHECK(near(ev("sin(30)"), 0.5));
    CHECK(ev("sin(180)") == 0);
    CHECK(near(ev("cos 60"), 0.5));
    CHECK(near(ev("tan(45)"), 1));
    CHECK(!eval("tan(90)").ok);
    CHECK(near(ev("asin(0.5)"), 30));
    CHECK(near(ev("sin(pi/2)", false), 1));
    CHECK(near(ev("sqrt(16)"), 4));
    CHECK(near(ev("cbrt(27)"), 3));
    CHECK(near(ev("log(1000)"), 3));
    CHECK(near(ev("ln(e)"), 1));
    CHECK(near(ev("3.2e-4*2"), 6.4e-4));
    CHECK(near(ev("2x10^5"), 2e5));           // typed the way it is written
    CHECK(near(ev("6.63x10^-34*3x10^8"), 6.63e-34 * 3e8));
    CHECK(near(ev("3x4"), 12));
    CHECK(near(ev("2pi"), 2 * M_PI));
    CHECK(near(ev("3(4+1)"), 15));
    CHECK(near(ev("2e"), 2 * M_E));
    CHECK(near(ev("5!"), 120));
    CHECK(near(ev("abs(-3)"), 3));
    CHECK(near(eval("ans*2", true, 21).value, 42));
    CHECK(eval("1/0").error == "Can't divide by 0");
    CHECK(eval("sqrt(-1)").error == "Math error");
    CHECK(eval("2+").error == "Syntax error");
    CHECK(eval("(2+3").error == "Missing )");
    CHECK(eval("2+3)").error == "Extra )");
    CHECK(eval("foo(2)").error == "Unknown name");
    CHECK(!eval("").ok && eval("").error.empty());
    CHECK(near(number("2*9.8").value, 19.6));

    // ---- periodic table
    CHECK(ELEMENTS[0].z == 1 && !strcmp(ELEMENTS[0].symbol, "H"));
    for (int i = 0; i < ELEMENT_COUNT; ++i) CHECK(ELEMENTS[i].z == i + 1);
    CHECK(massText(ELEMENTS[16]) == "35.5");   // Cl
    CHECK(massText(ELEMENTS[28]) == "63.5");   // Cu
    CHECK(massText(ELEMENTS[5]) == "12");      // C
    CHECK(massText(ELEMENTS[0]) == "1");       // H
    CHECK(massText(ELEMENTS[42]) == "[98]");   // Tc
    CHECK(massText(ELEMENTS[25]) == "56");     // Fe 55.845
    CHECK(massText(ELEMENTS[29]) == "65");     // Zn 65.38
    CHECK(massText(ELEMENTS[11]) == "24");     // Mg 24.305
    CHECK(!strcmp(ELEMENTS[12].name, "Aluminium") && !strcmp(ELEMENTS[15].name, "Sulfur") && !strcmp(ELEMENTS[54].name, "Caesium"));
    CHECK(group(1) == 1 && group(2) == 18 && group(6) == 14 && group(17) == 17 && group(19) == 1);
    CHECK(group(26) == 8 && group(29) == 11 && group(57) == 0 && group(72) == 4 && group(80) == 12);
    CHECK(group(86) == 18 && group(89) == 0 && group(104) == 4 && group(118) == 18);
    CHECK(period(1) == 1 && period(11) == 3 && period(26) == 4 && period(118) == 7);
    CHECK(shells(11) == "2,8,1" && shells(20) == "2,8,8,2" && shells(2) == "2" && shells(21).empty());
    CHECK(!strcmp(metalType('h'), "Non-metal") && !strcmp(metalType('a'), "Metal"));
    CHECK(matches(ELEMENTS[25], "fe") && matches(ELEMENTS[25], "iro") && matches(ELEMENTS[25], "26"));
    CHECK(!matches(ELEMENTS[25], "ox") && matches(ELEMENTS[7], "ox"));
    for (int i = 0; i < ELEMENT_COUNT; ++i) CHECK(bySymbol(ELEMENTS[i].symbol, strlen(ELEMENTS[i].symbol)) == &ELEMENTS[i]);

    // ---- molar mass (Year 10 rounded masses)
    double g; std::vector<Part> parts; std::string err;
    CHECK(molarMass("H2O", g, parts, err) && near(g, 18));
    CHECK(molarMass("NaCl", g, parts, err) && near(g, 58.5));
    CHECK(molarMass("Ca(OH)2", g, parts, err) && near(g, 74));
    CHECK(molarMass("(NH4)2SO4", g, parts, err) && near(g, 132));
    CHECK(molarMass("CuSO4.5H2O", g, parts, err) && near(g, 249.5));
    CHECK(molarMass("CuSO4*5H2O", g, parts, err) && near(g, 249.5));
    CHECK(molarMass("C6H12O6", g, parts, err) && near(g, 180));
    CHECK(molarMass("CH3COOH", g, parts, err) && near(g, 60) && parts.size() == 3 && parts[0].z == 6 && near(parts[0].count, 2));
    CHECK(molarMass("CO2", g, parts, err) && near(g, 44));
    CHECK(molarMass("Co", g, parts, err) && near(g, 59));
    CHECK(molarMass("Al2(SO4)3", g, parts, err) && near(g, 342));
    CHECK(!molarMass("Xx2", g, parts, err) && err == "Unknown element X");
    CHECK(!molarMass("Ca(OH2", g, parts, err) && err == "Missing bracket");
    CHECK(!molarMass("h2o", g, parts, err));
    CHECK(!molarMass("", g, parts, err));

    // ---- conversions
    const Category &T = CATEGORIES[1];
    CHECK(T.temperature && near(fromBase(T, 1, toBase(T, 0, 25)), 298.15));
    CHECK(near(fromBase(T, 2, toBase(T, 0, 100)), 212));
    CHECK(near(fromBase(T, 0, toBase(T, 2, 32)), 0));
    const Category &P = CATEGORIES[2];
    CHECK(near(fromBase(P, 2, toBase(P, 4, 1)), 101.325));
    const Category &S = CATEGORIES[4];
    CHECK(near(fromBase(S, 0, toBase(S, 1, 36)), 10));

    // ---- solvers: one blank gets filled
    auto solve = [](int s, double a, double b, double c, double d, int blank, double expect) {
        double v[4] = {a, b, c, d};
        bool k[4] = {true, true, true, true};
        k[blank] = false;
        int r = SOLVERS[s].solve(v, k);
        return r == blank && near(v[blank], expect);
    };
    CHECK(!strcmp(SOLVERS[0].title, "Moles") && solve(0, 0, 36, 18, 0, 0, 2));      // n = m/M
    CHECK(solve(0, 2, 0, 18, 0, 1, 36));
    CHECK(solve(1, 0, 0.5, 250, 0, 0, 2));                                           // c = n / V(mL)
    CHECK(solve(1, 2, 0, 250, 0, 1, 0.5));
    CHECK(solve(1, 2, 0.5, 0, 0, 2, 250));
    CHECK(solve(2, 2, 50, 0.5, 0, 3, 200));                                          // C1V1 = C2V2
    CHECK(solve(2, 0, 50, 0.5, 200, 0, 2));
    CHECK(solve(3, 0, 20, 10, 0, 0, 2));                                             // d = m/V
    CHECK(solve(4, 0, 2, 6, 0, 0, 12) && solve(4, 12, 0, 6, 0, 1, 2));               // V = IR
    CHECK(solve(7, 0, 2, 3, 0, 0, 9) && solve(7, 9, 2, 0, 0, 2, 3) && solve(7, 9, 0, 3, 0, 1, 2)); // Ek
    CHECK(solve(8, 0, 2, 9.8, 10, 0, 196) && solve(8, 196, 2, 9.8, 0, 3, 10));       // Ep = mgh
    { double v[3] = {0, 5, 0}; bool k[3] = {true, true, false}; CHECK(SOLVERS[0].solve(v, k) == -2); } // n=0 -> M?
    { double v[3] = {1, 2, 3}; bool k[3] = {true, true, true}; CHECK(SOLVERS[0].solve(v, k) == -1); }

    // ---- helpers
    double sec;
    CHECK(parseDuration("90", sec) && near(sec, 90));
    CHECK(parseDuration("1:30", sec) && near(sec, 90));
    CHECK(parseDuration("1:02:03", sec) && near(sec, 3723));
    CHECK(!parseDuration("1:x", sec) && !parseDuration("", sec) && !parseDuration("1::2", sec));
    CHECK(clock(75.25) == "01:15.25" && clock(3675.5) == "1:01:15.50" && clock(0) == "00:00.00");
    CHECK(clock(59.2, false) == "01:00" && clock(0.3, false) == "00:01" && clock(0, false) == "00:00");
    CHECK(near(percentError(9.5, 9.8), 3.0612244898, 1e-6));
    Stats st = stats({2.0, 4.0, 4.0, 4.0, 5.0, 5.0, 7.0, 9.0});
    CHECK(st.n == 8 && near(st.mean, 5) && near(st.sd, 2.1380899353, 1e-8) && st.min == 2 && st.max == 9);
    CHECK(stats({}).n == 0 && stats({3.0}).sd == 0);

    printf("PASS: %d Lab checks (number display, calculator, periodic table, molar mass, conversions, solvers, timers)\n", checks);
    return 0;
}
