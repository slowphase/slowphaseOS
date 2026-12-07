#pragma once
// slowphaseOS Lab: the parts with no screen or hardware (number display, calculator, periodic table,
// molar mass, unit factors, solvers). Plain C++ so they can be tested on the computer.
#include <stdint.h>
#include <string>
#include <vector>

namespace lab {

// ---- number display ----
// Plain decimals wherever they fit: rounded to 3 decimal places, but never fewer than 2 significant
// figures (0.584321 -> 0.584, 0.0042 -> 0.0042), trailing zeros dropped (25, not 25.000). Only a number
// too long for `maxChars` (Planck's constant, Avogadro's number) falls back to "6.63 x10^-34".
std::string fmt(double v, int maxChars = 20);

// ---- calculator ----
// + - * / ^ ( ) !, implicit multiplication (2pi, 3(4)), "x" between values as times, E or e exponents
// (3.2e-4), x10^ (2x10^5). Functions: sin cos tan asin acos atan sqrt cbrt ln log exp abs.
// Names: pi, e, ans. Trig in degrees unless `degrees` is false.
struct Eval {
    bool ok = false;
    double value = 0;
    std::string error; // "Syntax error", "Math error", ...
};
Eval eval(const std::string &expr, bool degrees = true, double ans = 0);
// A typed value: a number or a small expression ("2*9.8"). Empty text gives ok=false, error "".
Eval number(const std::string &text);

// ---- periodic table ----
constexpr int ELEMENT_COUNT = 118;
struct Element {
    uint8_t z;
    const char *symbol;
    const char *name;
    uint16_t massTenths; // relative atomic mass x 10, rounded the Year 10 way (Cl 355)
    uint8_t massNumber;  // 1: no stable isotope, the value is a mass number, shown in brackets
    char category;       // a alkali, e alkaline earth, t transition, p post-transition, m metalloid,
                         // n non-metal, h halogen, g noble gas, l lanthanide, c actinide
};
extern const Element ELEMENTS[ELEMENT_COUNT];
double mass(const Element &e);
std::string massText(const Element &e); // "35.5", "12", "[98]"
int period(int z);
int group(int z);                       // 1..18; 0 for the lanthanides and actinides (f-block)
const char *categoryName(char c);       // "Alkali metal", ...
const char *metalType(char c);          // "Metal", "Non-metal", "Metalloid"
std::string shells(int z);              // "2,8,1" for Z 1..20, "" above
const Element *bySymbol(const char *s, size_t len);
// Search: number, exact symbol, or name/symbol starting with the text (case-insensitive).
bool matches(const Element &e, const std::string &query);

// ---- molar mass ----
struct Part {
    int z;
    double count;
};
// "H2O", "Ca(OH)2", "(NH4)2SO4", "CuSO4.5H2O" (also * or a space before the water). Uses the table's
// rounded masses, so answers match Year 10 working (H2O = 18, NaCl = 58.5).
bool molarMass(const std::string &formula, double &grams, std::vector<Part> &parts, std::string &error);

// ---- conversions ----
struct Unit {
    const char *name;
    double factor; // value in the category's base unit = value * factor (temperature: special)
};
struct Category {
    const char *title;
    const Unit *units;
    int count;
    bool temperature;
};
extern const Category CATEGORIES[];
extern const int CATEGORY_COUNT;
double toBase(const Category &c, int unit, double v);
double fromBase(const Category &c, int unit, double base);

// ---- solvers ----
// One equation with n quantities; fill the one left empty. known[i] says which values were typed.
// Returns the index solved, -1 if nothing to solve, -2 if the numbers do not work (divide by zero...).
struct Quantity {
    const char *symbol;
    const char *name;
    const char *unit;
};
struct Solver {
    const char *title;
    const char *equation;
    const Quantity *q;
    int count;
    int (*solve)(double *v, const bool *known);
    const char *note; // shown under the equation, may be nullptr
};
extern const Solver SOLVERS[];
extern const int SOLVER_COUNT;

// ---- small helpers used by the screens ----
// "1:30", "90", "1:02:03" -> seconds. false if not a time.
bool parseDuration(const std::string &s, double &seconds);
// 75.25 s -> "01:15.25" (hundredths), over an hour "1:01:15.25"
std::string clock(double seconds, bool hundredths = true);
double percentError(double experimental, double accepted);
struct Stats {
    int n = 0;
    double mean = 0, sd = 0, min = 0, max = 0;
};
Stats stats(const std::vector<double> &v); // sd: sample standard deviation (n - 1)

} // namespace lab
