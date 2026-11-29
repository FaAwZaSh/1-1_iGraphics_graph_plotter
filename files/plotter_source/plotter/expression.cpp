#include "expression.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

#include "geometry.h"

namespace plotter {

namespace {

struct Function {
    const char* name;
    double (*fn)(double);
};

const Function kFunctions[] = {
    {"sin",  [](double v) { return std::sin(v); }},
    {"cos",  [](double v) { return std::cos(v); }},
    {"tan",  [](double v) { return std::tan(v); }},
    {"csc",  [](double v) { return 1.0 / std::sin(v); }},
    {"cosec",[](double v) { return 1.0 / std::sin(v); }},
    {"sec",  [](double v) { return 1.0 / std::cos(v); }},
    {"cot",  [](double v) { return std::cos(v) / std::sin(v); }},

    {"asin", [](double v) { return std::asin(v); }},
    {"arcsin", [](double v) { return std::asin(v); }},
    {"acos", [](double v) { return std::acos(v); }},
    {"arccos", [](double v) { return std::acos(v); }},
    {"atan", [](double v) { return std::atan(v); }},
    {"arctan", [](double v) { return std::atan(v); }},
    {"acsc", [](double v) { return std::asin(1.0 / v); }},
    {"acosec", [](double v) { return std::asin(1.0 / v); }},
    {"arccsc", [](double v) { return std::asin(1.0 / v); }},
    {"arccosec", [](double v) { return std::asin(1.0 / v); }},
    {"asec", [](double v) { return std::acos(1.0 / v); }},
    {"arcsec", [](double v) { return std::acos(1.0 / v); }},
    {"acot", [](double v) { return std::atan(1.0 / v); }},
    {"arccot", [](double v) { return std::atan(1.0 / v); }},

    {"sinh", [](double v) { return std::sinh(v); }},
    {"cosh", [](double v) { return std::cosh(v); }},
    {"tanh", [](double v) { return std::tanh(v); }},

    {"exp",  [](double v) { return std::exp(v); }},
    {"ln",   [](double v) { return std::log(v); }},
    {"log",  [](double v) { return std::log10(v); }},
    {"sqrt", [](double v) { return std::sqrt(v); }},
    {"cbrt", [](double v) { return v < 0.0 ? -std::pow(-v, 1.0 / 3.0) : std::pow(v, 1.0 / 3.0); }},
    {"abs",  [](double v) { return std::fabs(v); }},
    {"floor",[](double v) { return std::floor(v); }},
    {"ceil", [](double v) { return std::ceil(v); }},
    {"sign", [](double v) { return v > 0.0 ? 1.0 : (v < 0.0 ? -1.0 : 0.0); }},
};

const Function* findFunction(const std::string& name) {
    for (const Function& f : kFunctions)
        if (name == f.name) return &f;
    return nullptr;
}

inline int asInt(char c) { return static_cast<unsigned char>(c); }

}  // namespace

// ---------------------------------------------------------------------------
// Recursive-descent parser.  Grammar (lowest precedence first):
//   expression := term (('+' | '-') term)*
//   term       := unary (('*' | '/') unary | power)*          // a bare factor = implicit '*'
//   unary      := ('-' | '+') unary | power
//   power      := primary ('^' unary)?
//   primary    := number | 'x' | 'pi' | 'e' | name '(' expression ')' | '(' expression ')'
// ---------------------------------------------------------------------------
class Expression::Parser {
public:
    Parser(const std::string& text, std::vector<Node>& nodes) : s_(text), nodes_(nodes) {}

    int run() {
        const int root = expression();
        if (root < 0) return -1;
        skipSpaces();
        if (pos_ < s_.size()) return fail(std::string("Unexpected '") + s_[pos_] + "'", pos_);
        return root;
    }

    const std::string& error() const { return error_; }

private:
    char peek() const { return pos_ < s_.size() ? s_[pos_] : '\0'; }
    void skipSpaces() { while (peek() == ' ') ++pos_; }

    int fail(const std::string& message, std::size_t at) {
        char column[24];
        snprintf(column, sizeof column, " at column %d", static_cast<int>(at) + 1);
        error_ = message + column;
        return -1;
    }

    int make(Kind kind, double value, int a, int b, double (*fn)(double) = nullptr) {
        Node n = {kind, value, a, b, fn};
        nodes_.push_back(n);
        return static_cast<int>(nodes_.size()) - 1;
    }

    bool startsFactor() {
        skipSpaces();
        const char c = peek();
        return std::isdigit(asInt(c)) || c == '.' || c == '(' || std::isalpha(asInt(c));
    }

    int expression() {
        int left = term();
        if (left < 0) return -1;
        for (;;) {
            skipSpaces();
            const char c = peek();
            if (c != '+' && c != '-') return left;
            ++pos_;
            const int right = term();
            if (right < 0) return -1;
            left = make(c == '+' ? kAdd : kSubtract, 0.0, left, right);
        }
    }

    int term() {
        int left = unary();
        if (left < 0) return -1;
        for (;;) {
            skipSpaces();
            const char c = peek();
            int right;
            Kind kind = kMultiply;
            if (c == '*' || c == '/') {
                ++pos_;
                right = unary();
                kind = c == '*' ? kMultiply : kDivide;
            } else if (startsFactor()) {
                right = power();                    // 2x, 3sin(x), (x+1)(x-1)
            } else {
                return left;
            }
            if (right < 0) return -1;
            left = make(kind, 0.0, left, right);
        }
    }

    int unary() {
        skipSpaces();
        if (peek() == '-') {
            ++pos_;
            const int operand = unary();
            return operand < 0 ? -1 : make(kNegate, 0.0, operand, -1);
        }
        if (peek() == '+') {
            ++pos_;
            return unary();
        }
        return power();
    }

    int power() {
        const int base = primary();
        if (base < 0) return -1;
        skipSpaces();
        if (peek() != '^') return base;
        ++pos_;
        const int exponent = unary();               // right-associative, allows 2^-x
        return exponent < 0 ? -1 : make(kPower, 0.0, base, exponent);
    }

    int primary() {
        skipSpaces();
        const char c = peek();
        if (std::isdigit(asInt(c)) || c == '.') return number();
        if (c == '(') {
            ++pos_;
            const int inner = expression();
            if (inner < 0) return -1;
            skipSpaces();
            if (peek() != ')') return fail("Missing ')'", pos_);
            ++pos_;
            return inner;
        }
        if (std::isalpha(asInt(c))) return name();
        if (pos_ >= s_.size()) return fail("Formula ends too early", pos_);
        return fail(std::string("Unexpected '") + c + "'", pos_);
    }

    int number() {
        const std::size_t start = pos_;
        while (std::isdigit(asInt(peek()))) ++pos_;
        if (peek() == '.') {
            ++pos_;
            while (std::isdigit(asInt(peek()))) ++pos_;
        }
        if (pos_ == start + 1 && s_[start] == '.') return fail("Bad number", start);
        if (peek() == 'e') {                        // 1.5e3, but "2e" means 2*e
            std::size_t q = pos_ + 1;
            if (q < s_.size() && (s_[q] == '+' || s_[q] == '-')) ++q;
            if (q < s_.size() && std::isdigit(asInt(s_[q]))) {
                pos_ = q;
                while (std::isdigit(asInt(peek()))) ++pos_;
            }
        }
        const double value = std::strtod(s_.substr(start, pos_ - start).c_str(), nullptr);
        if (!std::isfinite(value)) return fail("Number too large", start);
        return make(kNumber, value, -1, -1);
    }

    int name() {
        const std::size_t start = pos_;
        while (std::isalpha(asInt(peek()))) ++pos_;
        const std::string word = s_.substr(start, pos_ - start);

        if (const Function* f = findFunction(word)) {
            skipSpaces();
            if (peek() != '(') return fail("Expected '(' after " + word, pos_);
            ++pos_;
            const int argument = expression();
            if (argument < 0) return -1;
            skipSpaces();
            if (peek() != ')') return fail("Missing ')'", pos_);
            ++pos_;
            return make(kCall, 0.0, argument, -1, f->fn);
        }
        if (word == "x") return make(kVariable, 0.0, -1, -1);
        if (word == "pi") return make(kNumber, kPi, -1, -1);
        if (word == "e") return make(kNumber, 2.71828182845904523536, -1, -1);
        if (word == "y") return fail("Write the formula in x", start);
        return fail("Unknown name '" + word.substr(0, 12) + "'", start);
    }

    const std::string& s_;
    std::vector<Node>& nodes_;
    std::size_t pos_ = 0;
    std::string error_;
};

bool Expression::parse(const std::string& text, Expression& out, std::string& error) {
    std::string s;
    s.reserve(text.size());
    for (char c : text) s.push_back(static_cast<char>(std::tolower(asInt(c))));

    // an optional "y =" in front is blanked out (blanks keep the column numbers right)
    std::size_t p = 0;
    while (p < s.size() && s[p] == ' ') ++p;
    if (p < s.size() && s[p] == 'y') {
        std::size_t q = p + 1;
        while (q < s.size() && s[q] == ' ') ++q;
        if (q < s.size() && s[q] == '=')
            for (std::size_t i = 0; i <= q; ++i) s[i] = ' ';
    }

    bool blank = true;
    for (char c : s) blank = blank && c == ' ';
    if (blank) {
        error = "Type a formula, for example 2*sin(x)+1";
        return false;
    }

    Expression result;
    Parser parser(s, result.nodes_);
    result.root_ = parser.run();
    if (result.root_ < 0) {
        error = parser.error();
        return false;
    }
    out = result;
    return true;
}

double Expression::eval(double x) const {
    return root_ < 0 ? std::numeric_limits<double>::quiet_NaN() : evalNode(root_, x);
}

double Expression::evalNode(int index, double x) const {
    const Node& n = nodes_[static_cast<std::size_t>(index)];
    switch (n.kind) {
        case kNumber:   return n.value;
        case kVariable: return x;
        case kNegate:   return -evalNode(n.a, x);
        case kAdd:      return evalNode(n.a, x) + evalNode(n.b, x);
        case kSubtract: return evalNode(n.a, x) - evalNode(n.b, x);
        case kMultiply: return evalNode(n.a, x) * evalNode(n.b, x);
        case kDivide:   return evalNode(n.a, x) / evalNode(n.b, x);
        case kPower:    return std::pow(evalNode(n.a, x), evalNode(n.b, x));
        case kCall:     return n.fn(evalNode(n.a, x));
    }
    return std::numeric_limits<double>::quiet_NaN();
}

}  // namespace plotter
