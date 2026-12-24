/* What the translation leaves expensive in a pixel stage, seen in the compiled code (NAK's assembly):
 *
 * - FORCE_DEGAMMA. Nearly every colour texture of the game is read through a sampler with it, and the recompiler turns
 *   it into `c > 0.04045 ? pow((c + 0.055) / 1.055, 2.4) : c / 12.92` for each channel. The compiler makes a real branch
 *   of every one (a pow is not worth computing for nothing): 12 divergent branches and 24 log2/exp2, at a quarter of the
 *   rate or less, in an ordinary material; 75 branches in the 25-tap blur. Here: a polynomial, within 0.29/255 of the
 *   curve everywhere from 0 to 1 (measured on the encoded value; switch2/tools/shader_opt/fit.py), six multiply-adds.
 *   Only for the three channels of a colour; a lone channel (a depth or a mask read through such a sampler, which may go
 *   past 1) keeps the exact curve, computed without the branch.
 * - The coordinates kept from NaN and infinity (gow3_fin): a guard of the Switch 1's GPU, 4 instructions a texture.
 * - textureSize() of the "unnormalized" samplers in every full-screen pass: a texture query, conversions and divisions
 *   per pixel for a number that is the same in the whole draw. It comes in the draw's block (gow3_ti).
 * - `if` around a square root or a copy: a select. */
#include "gow3_glsl_opt.h"
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

namespace Gow3Opt {
namespace {
bool Word(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
size_t WordEnd(const std::string& s, size_t at) {
    while (at < s.size() && Word(s[at])) at++;
    return at;
}
size_t WordBegin(const std::string& s, size_t end) {
    while (end > 0 && Word(s[end - 1])) end--;
    return end;
}
bool At(const std::string& s, size_t at, const char* text) { return s.compare(at, std::strlen(text), text) == 0; }
int Replace(std::string& s, const std::string& from, const std::string& to) {
    int n = 0;
    for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size())) s.replace(at, from.size(), to), n++;
    return n;
}
constexpr const char* Helpers =
    "float gow3_dg(float c) { return c * fma(c, fma(c, fma(c, fma(c, fma(c, -1.725500822, 4.894676208), -5.23062706), 2.941426039),"
    " 0.04900163412), 0.07102350146); }\n"
    "float gow3_dgx(float c, float hi, float lo) { return mix(lo, pow(hi, 2.4), c > 0.04045); }\n";

/* (X > 0.04045) ? pow(Y, 2.4) : Z */
void Decodes(std::string& s, Counts& n) {
    static const char Mid[] = " > 0.040449999272823333740234375) ? pow(", Tail[] = ", 2.400000095367431640625) : ";
    struct Found {
        size_t begin, end;
        std::string x, y, z;
    };
    std::vector<Found> found;
    std::map<std::string, unsigned> channels; /* the vec4 a decoded value comes from: which of its channels are decoded */
    std::map<std::string, std::string> source;
    for (size_t at = s.find(Mid); at != std::string::npos; at = s.find(Mid, at + 1)) {
        const size_t x0 = WordBegin(s, at), y0 = at + sizeof(Mid) - 1, y1 = WordEnd(s, y0);
        if (!x0 || s[x0 - 1] != '(' || x0 == at || y1 == y0 || !At(s, y1, Tail)) continue;
        const size_t z0 = y1 + sizeof(Tail) - 1, z1 = WordEnd(s, z0);
        if (z1 == z0 || (s[z1] != ')' && s[z1] != ';')) continue;
        Found f{x0 - 1, z1, s.substr(x0, at - x0), s.substr(y0, y1 - y0), s.substr(z0, z1 - z0)};
        const std::string decl = "float " + f.x + " = ";
        const size_t d = s.rfind(decl, at);
        if (d != std::string::npos) {
            const size_t v0 = d + decl.size(), v1 = WordEnd(s, v0);
            if (v1 > v0 && s[v1] == '.' && s[v1 + 1] >= 'x' && s[v1 + 1] <= 'z' && s[v1 + 2] == ';') {
                source[f.x] = s.substr(v0, v1 - v0);
                channels[source[f.x]] |= 1u << (s[v1 + 1] - 'x');
            }
        }
        found.push_back(f);
    }
    for (size_t i = found.size(); i-- > 0;) {
        const Found& f = found[i];
        const auto from = source.find(f.x);
        const bool colour = from != source.end() && channels[from->second] == 7;
        s.replace(f.begin, f.end - f.begin, colour ? "gow3_dg(" + f.x + ")" : "gow3_dgx(" + f.x + ", " + f.y + ", " + f.z + ")");
        (colour ? n.decodes : n.exact)++;
    }
}

/* uvec4 S = uvec4(uvec2(gow3_ss(textureSize(ps_texU, int(0u)), U)), 0u, 0u);  with only  ... / float(S.x)  after it */
void Sizes(std::string& s, Counts& n) {
    static const char Block[] = "int gow3_base_instance; };", Head[] = " = uvec4(uvec2(gow3_ss(textureSize(ps_tex";
    if (s.find(Block) == std::string::npos) return;
    for (size_t at = s.find(Head); at != std::string::npos;) {
        const size_t name0 = WordBegin(s, at), line_end = s.find('\n', at), decl0 = name0 - 6; /* "uvec4 " */
        const std::string name = s.substr(name0, at - name0);
        size_t p = s.find("int(0u)), ", at);
        bool ok = line_end != std::string::npos && p < line_end && At(s, decl0, "uvec4 ");
        const unsigned unit = ok ? unsigned(std::atoi(s.c_str() + p + 10)) : InverseSizes;
        ok = ok && unit < InverseSizes && s.substr(p + 10, line_end - p - 10) == std::to_string(unit) + ")), 0u, 0u);";
        std::vector<size_t> uses;
        for (size_t u = s.find(name, line_end); ok && u != std::string::npos; u = s.find(name, u + 1)) {
            if (Word(s[u - 1]) || Word(s[u + name.size()])) continue;
            const size_t c = u + name.size();
            ok = u >= 9 && At(s, u - 9, " / float(") && s[c] == '.' && (s[c + 1] == 'x' || s[c + 1] == 'y') && s[c + 2] == ')';
            uses.push_back(u);
        }
        if (!ok) {
            at = s.find(Head, at + 1);
            continue;
        }
        for (size_t i = uses.size(); i-- > 0;) {
            const size_t u = uses[i], c = u + name.size();
            s.replace(u - 9, c + 3 - (u - 9), " * gow3_ti[" + std::to_string(unit) + "]." + s[c + 1]);
        }
        s.erase(decl0, line_end + 1 - decl0);
        n.sizes++;
        at = s.find(Head, decl0);
    }
    if (n.sizes) Replace(s, Block, "int gow3_base_instance; vec4 gow3_ti[" + std::to_string(InverseSizes) + "]; };");
}

/* one line of the text, without its indentation */
struct Line {
    size_t begin, end;
    std::string text;
};
bool NextLine(const std::string& s, size_t at, Line& l) {
    if (at >= s.size()) return false;
    l.begin = at;
    l.end = s.find('\n', at);
    if (l.end == std::string::npos) return false;
    while (at < l.end && s[at] == ' ') at++;
    l.text = s.substr(at, l.end - at);
    l.end++;
    return true;
}
/* uint A; if (C) { [float T = E;] A = X; } else { [float T = E;] A = Y; }   (either side) */
void Selects(std::string& s, Counts& n) {
    for (size_t at = s.find("    uint _"); at != std::string::npos; at = s.find("    uint _", at + 1)) {
        if (at && s[at - 1] != '\n' && s[at - 1] != ' ') continue;
        const size_t begin = s.rfind('\n', at) + 1;
        Line l;
        if (!NextLine(s, begin, l)) return;
        const size_t semi = l.text.find(';');
        if (semi + 1 != l.text.size() || l.text.find('=') != std::string::npos) continue;
        const std::string a = l.text.substr(5, semi - 5);
        Line c, t;
        if (!NextLine(s, l.end, c) || c.text.compare(0, 4, "if (") || c.text.back() != ')') continue;
        std::string cond = c.text.substr(4, c.text.size() - 5);
        const bool negated = !cond.empty() && cond[0] == '!';
        const std::string plain = negated ? cond.substr(1) : cond;
        if (plain.empty() || WordEnd(plain, 0) != plain.size()) continue;
        std::string temps, value[2];
        size_t p = c.end;
        bool ok = true;
        for (int side = 0; side < 2 && ok; side++) {
            if (side) {
                ok = NextLine(s, p, t) && t.text == "else";
                p = t.end;
            }
            ok = ok && NextLine(s, p, t) && t.text == "{";
            if (!ok) break;
            p = t.end;
            for (int k = 0; k < 3; k++) {
                if (!(ok = NextLine(s, p, t))) break;
                p = t.end;
                if (t.text.compare(0, a.size() + 3, a + " = ") == 0) {
                    value[side] = t.text.substr(a.size() + 3, t.text.size() - a.size() - 4);
                    break;
                }
                /* a value of its own, computed from others: free to compute always */
                ok = k < 2 && t.text.compare(0, 7, "float _") == 0 && t.text.find("tex") == std::string::npos && t.text.back() == ';' &&
                     t.text.find('?') == std::string::npos;
                if (!ok) break;
                temps += "    " + t.text + "\n";
            }
            ok = ok && !value[side].empty() && value[side].find("tex") == std::string::npos && value[side].find('?') == std::string::npos;
            ok = ok && NextLine(s, p, t) && t.text == "}";
            p = t.end;
        }
        if (!ok) continue;
        const std::string& yes = value[negated ? 1 : 0];
        const std::string& no = value[negated ? 0 : 1];
        const std::string text = temps + "    uint " + a + " = floatBitsToUint(mix(uintBitsToFloat(" + no + "), uintBitsToFloat(" + yes + "), " + plain + "));\n";
        s.replace(begin, p - begin, text);
        n.selects++;
        at = begin;
    }
}
/* ((A == 0.0) || (A == 0.0)) ? 0.0 : B   where float B = A * A;   the PS4's 0 * anything = 0, which a square has by itself */
void Squares(std::string& s, Counts& n) {
    static const char Mid[] = " == 0.0) || (", Tail[] = " == 0.0)) ? 0.0 : ";
    for (size_t at = s.find(Mid); at != std::string::npos; at = s.find(Mid, at + 1)) {
        const size_t a0 = WordBegin(s, at), b0 = at + sizeof(Mid) - 1, b1 = WordEnd(s, b0);
        const std::string a = s.substr(a0, at - a0);
        if (a.empty() || a0 < 2 || s[a0 - 1] != '(' || s[a0 - 2] != '(' || s.compare(b0, b1 - b0, a) || !At(s, b1, Tail)) continue;
        const size_t v0 = b1 + sizeof(Tail) - 1, v1 = WordEnd(s, v0);
        const std::string v = s.substr(v0, v1 - v0);
        if (v.empty() || s.rfind("float " + v + " = " + a + " * " + a + ";", at) == std::string::npos) continue;
        s.replace(a0 - 2, v1 - (a0 - 2), v);
        n.squares++;
        at = a0 - 2;
    }
}
/* The resolves of the PS4's multisampled targets add up N samples in a loop and divide by N. Here a target has one sample, so
 * every turn reads the same texel and adds the same values: one turn, divided by one, is the same mean. Only where nothing in
 * the loop looks at which turn it is, and what is carried from turn to turn is only added to:
 *     uint N = uint(E);  ...  G = F && (I < N);  if (!G) { break; } else { ... I2 = I + 1u; ... if (true) { I = I2; ... continue; } */
void Samples(std::string& s, Counts& n) {
    static const char Loop[] = "for (;;)";
    const size_t loop = s.find(Loop), end = s.find("if (true)", loop == std::string::npos ? 0 : loop);
    if (loop == std::string::npos || end == std::string::npos || s.find(Loop, loop + 1) != std::string::npos) return;
    const size_t less = s.find(" < _", loop), back = s.find("continue;", end), open = s.find('{', end);
    if (less == std::string::npos || less > end || back == std::string::npos || open == std::string::npos || open > back) return;
    const size_t i0 = WordBegin(s, less), n0 = less + 3, line = s.rfind('\n', less) + 1;
    const std::string index = s.substr(i0, less - i0), count = s.substr(n0, WordEnd(s, n0) - n0);
    if (s.substr(line, i0 - line).find(" && (") == std::string::npos) return;
    const std::string decl = "uint " + count + " = uint(";
    const size_t d = s.find(decl), d1 = d == std::string::npos ? d : s.find(");\n", d);
    if (d == std::string::npos || d1 == std::string::npos || d > loop) return;
    for (size_t u = s.find(count, d1); u != std::string::npos; u = s.find(count, u + 1)) {
        if (Word(s[u - 1]) || Word(s[u + count.size()]) || u == n0) continue;
        if (u < 6 || !At(s, u - 6, "float(") || s[u + count.size()] != ')') return;
    }
    /* the values carried: NAME = VALUE; before the continue */
    for (size_t at = open; (at = s.find(" = _", at + 1)) < back;) {
        const std::string name = s.substr(WordBegin(s, at), at - WordBegin(s, at));
        for (size_t u = s.find(name, loop); u < end; u = s.find(name, u + 1)) {
            if (Word(s[u - 1]) || Word(s[u + name.size()]) || u == i0) continue;
            const size_t after = u + name.size();
            if (name == index) {
                if (!At(s, after, " + 1u;")) return;
            } else if (u < line || u > less) {
                static const char Bits[] = "uintBitsToFloat(";
                const size_t b = u - (sizeof(Bits) - 1);
                if (!At(s, b, Bits) || !((At(s, b - 3, " + ") && At(s, after, ");")) || (At(s, b - 3, " = ") && At(s, after, ") + ")))) return;
            }
        }
    }
    s.replace(back, 9, "break;");
    s.replace(d1, 1, "), 1u)");
    s.insert(d + decl.size() - 5, "min(");
    n.samples++;
}
} // namespace

bool OptimizePixel(std::string& glsl, Counts* counts) {
    Counts n;
    const size_t main_at = glsl.find("void main()");
    if (main_at == std::string::npos) return false;
    for (const char* type : {"float", "vec2", "vec3", "vec4"}) {
        const std::string t = type;
        n.fin |= Replace(glsl, t + " gow3_fin(" + t + " v) { return clamp(v, " + (t == "float" ? "-1.0e6, 1.0e6" : t + "(-1.0e6), " + t + "(1.0e6)") + "); }",
                         t + " gow3_fin(" + t + " v) { return v; }") != 0;
    }
    Decodes(glsl, n);
    if (n.decodes || n.exact) glsl.insert(glsl.find("void main()"), Helpers);
    Sizes(glsl, n);
    Selects(glsl, n);
    Squares(glsl, n);
    Samples(glsl, n);
    if (counts) *counts = n;
    return n.fin || n.decodes || n.exact || n.sizes || n.selects || n.squares || n.samples;
}
} // namespace Gow3Opt
