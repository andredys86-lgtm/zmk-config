#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "tech.h"

#ifdef TECH_HOST_TEST
#define TECH_LOCK()
#define TECH_UNLOCK()
#else
#include <zephyr/kernel.h>
#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>
static K_MUTEX_DEFINE(tech_lock);
#define TECH_LOCK() k_mutex_lock(&tech_lock, K_FOREVER)
#define TECH_UNLOCK() k_mutex_unlock(&tech_lock)
#endif

#define K_DOT 10
#define K_BS 11
#define K_CLR 12
#define K_CW 17
#define K_CCW 18
#define K_TAP 19
#define K_HOLD 20

#define PI_V 3.14159265358979323846
#define MAXR 8
#define TXT_MAX 8

enum { M_LIST, M_CALC, M_PICK };
enum { C_OHM, C_LED, C_RES, C_DIV, C_TRI, C_CIR, C_DROP, C_SIZE, C_RC, C_COUNT };

/* mode list: 0 Calculator, 1..9 the technical calculators, 10 Bluetooth, 11 Exit */
#define LIST_N 12
#define LIST_CALC 0
#define LIST_BT 10
#define LIST_EXIT 11
#define LIST_VIS 4

static const char *const list_name[LIST_N] = {
    "Calculator", "Ohm calc", "LED resistor", "Resistors", "Volt divider", "Triangle",
    "Circle",     "Cable V drop", "Cable size", "RC calc", "BT profiles", "Exit",
};

/* ---------- quantities and units ---------- */

enum { Q_NONE, Q_R, Q_I, Q_U, Q_C, Q_T, Q_P, Q_F, Q_PW, Q_M, Q_MM2, Q_DEG, Q_PCT };

struct qty {
    uint8_t n;
    uint8_t def;
    const char *name[5];
    double mul[5];
};

static const struct qty qtab[] = {
    [Q_NONE] = {0, 0, {""}, {1}},
    [Q_R] = {3, 0, {"Ohm", "kOhm", "MOhm"}, {1, 1e3, 1e6}},
    [Q_I] = {3, 2, {"uA", "mA", "A"}, {1e-6, 1e-3, 1}},
    [Q_U] = {3, 1, {"mV", "V", "kV"}, {1e-3, 1, 1e3}},
    [Q_C] = {5, 4, {"pF", "nF", "uF", "mF", "F"}, {1e-12, 1e-9, 1e-6, 1e-3, 1}},
    [Q_T] = {3, 2, {"us", "ms", "s"}, {1e-6, 1e-3, 1}},
    [Q_P] = {2, 0, {"W", "kW"}, {1, 1e3}},
    [Q_F] = {3, 0, {"Hz", "kHz", "MHz"}, {1, 1e3, 1e6}},
    [Q_PW] = {4, 2, {"uW", "mW", "W", "kW"}, {1e-6, 1e-3, 1, 1e3}},
    [Q_M] = {0, 0, {""}, {1}},
    [Q_MM2] = {0, 0, {""}, {1}},
    [Q_DEG] = {0, 0, {""}, {1}},
    [Q_PCT] = {0, 0, {""}, {1}},
};

static const char *fixed_text(int q) {
    switch (q) {
    case Q_M:
        return "m";
    case Q_MM2:
        return "mm2";
    case Q_DEG:
        return "deg";
    case Q_PCT:
        return "%";
    default:
        return "";
    }
}

/* ---------- row definitions ---------- */

enum { CH_NONE, CH_MAT, CH_LAY, CH_TYPE, CH_LED };

struct choice_set {
    uint8_t n;
    const char *name[5];
};

static const struct choice_set cset[] = {
    [CH_NONE] = {0, {""}},
    [CH_MAT] = {2, {"Cu", "Al"}},
    [CH_LAY] = {2, {"Open", "Pipe"}},
    [CH_TYPE] = {3, {"DC", "AC1", "AC3"}},
    [CH_LED] = {5, {"RED", "YEL", "GRN", "BLU", "WHT"}},
};

static const char *const led_volts[5] = {"2.0", "2.1", "2.2", "3.0", "3.2"};

struct rdef {
    const char *label;
    uint8_t q;
    uint8_t choice; /* CH_*: the row is a choice row */
};

static const struct rdef d_ohm[] = {{"U", Q_U, 0}, {"I", Q_I, 0}, {"R", Q_R, 0}};
static const struct rdef d_led[] = {{"Us", Q_U, 0}, {"Ud", Q_U, 0}, {"I", Q_I, 0}};
static const struct rdef d_res[] = {{"R1", Q_R, 0}, {"R2", Q_R, 0}, {"R3", Q_R, 0},
                                    {"R4", Q_R, 0}, {"R5", Q_R, 0}};
static const struct rdef d_div[] = {{"Uin", Q_U, 0}, {"Uout", Q_U, 0}, {"R1", Q_R, 0}, {"R2", Q_R, 0}};
static const struct rdef d_tri[] = {{"a", Q_NONE, 0}, {"b", Q_NONE, 0}, {"c", Q_NONE, 0},
                                    {"A", Q_DEG, 0},  {"B", Q_DEG, 0}};
static const struct rdef d_cir[] = {{"r", Q_NONE, 0}, {"d", Q_NONE, 0}, {"C", Q_NONE, 0}, {"S", Q_NONE, 0}};
static const struct rdef d_drop[] = {{"Mat", Q_NONE, CH_MAT}, {"L", Q_M, 0},  {"S", Q_MM2, 0},
                                     {"U", Q_U, 0},           {"I", Q_I, 0},  {"P", Q_P, 0},
                                     {"Type", Q_NONE, CH_TYPE}, {"cos", Q_NONE, 0}};
static const struct rdef d_size[] = {{"Mat", Q_NONE, CH_MAT}, {"Lay", Q_NONE, CH_LAY}, {"U", Q_U, 0},
                                     {"I", Q_I, 0},           {"P", Q_P, 0},
                                     {"Type", Q_NONE, CH_TYPE}, {"cos", Q_NONE, 0}};
static const struct rdef d_rc[] = {{"R", Q_R, 0}, {"C", Q_C, 0}, {"t", Q_T, 0}};

static const struct rdef *defs(int c, int *n) {
    switch (c) {
    case C_OHM:
        *n = 3;
        return d_ohm;
    case C_LED:
        *n = 3;
        return d_led;
    case C_RES:
        *n = 5;
        return d_res;
    case C_DIV:
        *n = 4;
        return d_div;
    case C_TRI:
        *n = 5;
        return d_tri;
    case C_CIR:
        *n = 4;
        return d_cir;
    case C_DROP:
        *n = 8;
        return d_drop;
    case C_SIZE:
        *n = 7;
        return d_size;
    default:
        *n = 3;
        return d_rc;
    }
}

/* ---------- state ---------- */

struct row {
    char txt[TXT_MAX + 2];
    uint8_t unit;
    uint8_t choice;
    uint32_t stamp;
    bool calc; /* value filled in by the calculator */
    bool ok;
    double val; /* SI value of a calculated row */
    const char *err;
};

struct outv {
    bool ok;
    double val;
    const char *err;
};

static uint8_t mode;
static uint8_t cur; /* current calculator */
static struct row rows[MAXR];
static struct outv outs[3];
static int sel;
static int first;
static uint32_t seq;
static uint32_t version;

static int list_cur;
static int list_first;

static uint8_t pick_kind; /* 0 units, 1 choice, 2 LED colors */
static int pick_row;
static int pick_n;
static int pick_cur;
static int pick_first;
static const char *pick_name[5];

static bool typed(int r) {
    return rows[r].txt[0] != '\0';
}

static double parse_txt(const char *s) {
    double v = 0;
    double sc = 0.1;
    bool frac = false;
    for (; *s; s++) {
        if (*s == '.') {
            frac = true;
        } else if (!frac) {
            v = v * 10 + (*s - '0');
        } else {
            v += (*s - '0') * sc;
            sc /= 10;
        }
    }
    return v;
}

/* SI value of a typed row (unit applied) */
static double tv(int r) {
    int n;
    const struct rdef *d = defs(cur, &n);
    double v = parse_txt(rows[r].txt);
    return v * qtab[d[r].q].mul[rows[r].unit];
}

static bool is_choice(int r) {
    int n;
    const struct rdef *d = defs(cur, &n);
    return d[r].choice != CH_NONE;
}

static void clear_row(int r) {
    rows[r].txt[0] = '\0';
    rows[r].calc = false;
    rows[r].ok = false;
    rows[r].err = NULL;
    rows[r].stamp = 0;
}

static void open_calc(int c) {
    int n;
    const struct rdef *d;
    cur = (uint8_t)c;
    d = defs(c, &n);
    memset(rows, 0, sizeof(rows));
    memset(outs, 0, sizeof(outs));
    for (int i = 0; i < n; i++) {
        rows[i].unit = qtab[d[i].q].def;
    }
    if (c == C_DROP) {
        strcpy(rows[7].txt, "0.95");
        rows[6].choice = 1; /* AC1 */
    } else if (c == C_SIZE) {
        strcpy(rows[6].txt, "0.95");
        rows[5].choice = 1;
    }
    sel = 0;
    first = 0;
    seq = 0;
    mode = M_CALC;
}

static void tech_reset(void) {
    mode = M_LIST;
    list_cur = 0;
    list_first = 0;
}

/* ---------- visible rows ---------- */

/* rows of the cable calculators: Type and cos appear only while P is entered */
static bool row_visible(int r) {
    if (cur == C_DROP) {
        if (r == 6 || r == 7) {
            return typed(5);
        }
    } else if (cur == C_SIZE) {
        if (r == 5 || r == 6) {
            return typed(4);
        }
    }
    return true;
}

static int row_count(void) {
    int n;
    defs(cur, &n);
    return n;
}

static int vis_rows(void) {
    switch (cur) {
    case C_RES:
        return 3;
    case C_DROP:
    case C_SIZE:
        return 4;
    default:
        return row_count();
    }
}

static int visible_total(void) {
    int t = 0;
    for (int i = 0; i < row_count(); i++) {
        if (row_visible(i)) {
            t++;
        }
    }
    return t;
}

static int vis_pos(int r) {
    int p = 0;
    for (int i = 0; i < r; i++) {
        if (row_visible(i)) {
            p++;
        }
    }
    return p;
}

/* index of the n-th visible row */
static int vis_index(int p) {
    for (int i = 0; i < row_count(); i++) {
        if (row_visible(i)) {
            if (p == 0) {
                return i;
            }
            p--;
        }
    }
    return 0;
}

static void fix_window(void) {
    int vis = vis_rows();
    int total = visible_total();
    if (sel >= row_count()) {
        first = 0;
        return;
    }
    if (!row_visible(sel)) {
        sel = (cur == C_DROP) ? 5 : 4;
    }
    int p = vis_pos(sel);
    if (first > p) {
        first = p;
    }
    if (first + vis <= p) {
        first = p - vis + 1;
    }
    if (first + vis > total) {
        first = total - vis;
    }
    if (first < 0) {
        first = 0;
    }
}

/* ---------- calculations ---------- */

static void set_calc(int r, double v) {
    rows[r].calc = true;
    rows[r].ok = true;
    rows[r].val = v;
    rows[r].err = NULL;
}

static void set_calc_err(int r, const char *e) {
    rows[r].calc = true;
    rows[r].ok = false;
    rows[r].err = e;
}

/* keep n typed rows among the first m, the oldest typed ones are dropped */
static int normalize(int m, int n) {
    int cnt = 0;
    for (int i = 0; i < m; i++) {
        rows[i].calc = false;
        if (typed(i)) {
            cnt++;
        }
    }
    while (cnt > n) {
        int old = -1;
        for (int i = 0; i < m; i++) {
            if (typed(i) && (old < 0 || rows[i].stamp < rows[old].stamp)) {
                old = i;
            }
        }
        clear_row(old);
        cnt--;
    }
    return cnt;
}

static void calc_ohm(void) {
    if (normalize(3, 2) < 2) {
        return;
    }
    bool tu = typed(0);
    bool ti = typed(1);
    if (tu && ti) {
        double i = tv(1);
        if (i == 0) {
            set_calc_err(2, "ERROR");
        } else {
            set_calc(2, tv(0) / i);
        }
    } else if (tu) {
        double r = tv(2);
        if (r == 0) {
            set_calc_err(1, "ERROR");
        } else {
            set_calc(1, tv(0) / r);
        }
    } else {
        set_calc(0, tv(1) * tv(2));
    }
}

static void calc_div(void) {
    if (normalize(4, 3) < 3) {
        return;
    }
    if (!typed(1)) {
        double r = tv(2) + tv(3);
        if (r == 0) {
            set_calc_err(1, "ERROR");
        } else {
            set_calc(1, tv(0) * tv(3) / r);
        }
    } else if (!typed(0)) {
        double r2 = tv(3);
        if (r2 == 0) {
            set_calc_err(0, "ERROR");
        } else {
            set_calc(0, tv(1) * (tv(2) + r2) / r2);
        }
    } else {
        double uin = tv(0);
        double uo = tv(1);
        int t = !typed(2) ? 2 : 3;
        if (uo > uin) {
            set_calc_err(t, "Uout>Uin");
        } else if (uo == 0 || uo == uin) {
            set_calc_err(t, "ERROR");
        } else if (t == 2) {
            set_calc(2, tv(3) * (uin - uo) / uo);
        } else {
            set_calc(3, tv(2) * uo / (uin - uo));
        }
    }
}

static void calc_cir(void) {
    if (normalize(4, 1) < 1) {
        return;
    }
    int t = 0;
    for (int i = 0; i < 4; i++) {
        if (typed(i)) {
            t = i;
        }
    }
    double x = parse_txt(rows[t].txt);
    if (x <= 0) {
        for (int i = 0; i < 4; i++) {
            set_calc_err(i, "ERROR");
        }
        return;
    }
    double r = (t == 0) ? x : (t == 1) ? x / 2.0 : (t == 2) ? x / (2.0 * PI_V) : sqrt(x / PI_V);
    for (int i = 0; i < 4; i++) {
        if (i == t) {
            continue;
        }
        set_calc(i, (i == 0) ? r : (i == 1) ? 2.0 * r : (i == 2) ? 2.0 * PI_V * r : PI_V * r * r);
    }
}

static void calc_led(void) {
    if (!typed(0) || !typed(1) || !typed(2)) {
        return;
    }
    double us = tv(0);
    double ud = tv(1);
    double i = tv(2);
    if (i == 0) {
        outs[0].err = "ERROR";
        outs[1].err = "ERROR";
        return;
    }
    if (us <= ud) {
        outs[0].err = "NO R";
        return;
    }
    double r = (us - ud) / i;
    outs[0].ok = true;
    outs[0].val = r;
    outs[1].ok = true;
    outs[1].val = i * i * r;
}

static void calc_res(void) {
    double sum = 0;
    double inv = 0;
    bool zero = false;
    int n = 0;
    for (int i = 0; i < 5; i++) {
        if (!typed(i)) {
            continue;
        }
        double v = tv(i);
        n++;
        sum += v;
        if (v == 0) {
            zero = true;
        } else {
            inv += 1.0 / v;
        }
    }
    if (n == 0) {
        return;
    }
    outs[0].ok = true;
    outs[0].val = sum;
    outs[1].ok = true;
    outs[1].val = zero ? 0.0 : 1.0 / inv;
}

static void calc_tri(void) {
    if (normalize(5, 2) < 2) {
        return;
    }
    int t1 = -1;
    int t2 = -1;
    for (int i = 0; i < 5; i++) {
        if (typed(i)) {
            if (t1 < 0) {
                t1 = i;
            } else {
                t2 = i;
            }
        }
    }
    double v1 = parse_txt(rows[t1].txt);
    double v2 = parse_txt(rows[t2].txt);
    bool bad = false;
    for (int k = 0; k < 2; k++) {
        int t = k == 0 ? t1 : t2;
        double v = k == 0 ? v1 : v2;
        if (t < 3 && v <= 0) {
            bad = true;
        }
        if (t >= 3 && (v <= 0 || v >= 90)) {
            bad = true;
        }
    }
    if (t1 >= 3 && t2 >= 3) {
        bad = true;
    }
    if (bad) {
        for (int i = 0; i < 5; i++) {
            if (!typed(i)) {
                set_calc_err(i, "ERROR");
            }
        }
        outs[0].err = "ERROR";
        outs[1].err = "ERROR";
        return;
    }

    double a = 0;
    double b = 0;
    double c = 0;
    double A = 0;
    double B = 0;
    const double D2R = PI_V / 180.0;
    const double R2D = 180.0 / PI_V;
    if (t1 < 3 && t2 < 3) {
        if (t1 == 0 && t2 == 1) {
            a = v1;
            b = v2;
            c = sqrt(a * a + b * b);
            A = atan(a / b) * R2D;
            B = 90.0 - A;
        } else if (t1 == 0 && t2 == 2) {
            a = v1;
            c = v2;
            if (c <= a) {
                set_calc_err(1, "c<=a");
                outs[0].err = "c<=a";
                outs[1].err = "c<=a";
                set_calc_err(3, "c<=a");
                set_calc_err(4, "c<=a");
                return;
            }
            b = sqrt(c * c - a * a);
            A = asin(a / c) * R2D;
            B = 90.0 - A;
        } else {
            b = v1;
            c = v2;
            if (c <= b) {
                set_calc_err(0, "c<=b");
                outs[0].err = "c<=b";
                outs[1].err = "c<=b";
                set_calc_err(3, "c<=b");
                set_calc_err(4, "c<=b");
                return;
            }
            a = sqrt(c * c - b * b);
            B = asin(b / c) * R2D;
            A = 90.0 - B;
        }
    } else {
        int s = t1;
        double sv = v1;
        int an = t2;
        double av = v2;
        if (t1 >= 3) {
            s = t2;
            sv = v2;
            an = t1;
            av = v1;
        }
        double ar = av * D2R;
        if (an == 3) {
            A = av;
            B = 90.0 - av;
            if (s == 0) {
                a = sv;
                b = a / tan(ar);
                c = a / sin(ar);
            } else if (s == 1) {
                b = sv;
                a = b * tan(ar);
                c = b / cos(ar);
            } else {
                c = sv;
                a = c * sin(ar);
                b = c * cos(ar);
            }
        } else {
            B = av;
            A = 90.0 - av;
            if (s == 0) {
                a = sv;
                b = a * tan(ar);
                c = a / cos(ar);
            } else if (s == 1) {
                b = sv;
                a = b / tan(ar);
                c = b / sin(ar);
            } else {
                c = sv;
                b = c * sin(ar);
                a = c * cos(ar);
            }
        }
    }
    double vals[5] = {a, b, c, A, B};
    for (int i = 0; i < 5; i++) {
        if (!typed(i)) {
            set_calc(i, vals[i]);
        }
    }
    outs[0].ok = true;
    outs[0].val = a * b / 2.0;
    outs[1].ok = true;
    outs[1].val = a + b + c;
}

/* current from I or P; returns 0 ok, 1 not enough input, 2 error. */
static int current_of(int ri, int rp, int ru, int rt, int rc, double *i) {
    if (typed(ri)) {
        *i = tv(ri);
        return 0;
    }
    if (!typed(rp)) {
        return 1;
    }
    if (!typed(ru)) {
        return 1;
    }
    double p = tv(rp);
    double u = tv(ru);
    double cs = parse_txt(rows[rc].txt);
    if (u == 0) {
        return 2;
    }
    int type = rows[rt].choice;
    if (type == 0) {
        *i = p / u;
        return 0;
    }
    if (!typed(rc) || cs <= 0 || cs > 1) {
        return 2;
    }
    *i = (type == 1) ? p / (u * cs) : p / (1.7320508075688772 * u * cs);
    return 0;
}

static void calc_drop(void) {
    if (!typed(1) || !typed(2) || !typed(3)) {
        return;
    }
    double len = tv(1);
    double s = tv(2);
    double u = tv(3);
    double i;
    int rc = current_of(4, 5, 3, 6, 7, &i);
    if (rc == 1) {
        return;
    }
    if (rc == 2 || s == 0 || u == 0) {
        outs[0].err = "ERROR";
        outs[1].err = "ERROR";
        return;
    }
    double rho = (rows[0].choice == 0) ? 0.0175 : 0.028;
    double du;
    if (typed(5) && rows[6].choice == 2) {
        du = 1.7320508075688772 * i * rho * len / s;
    } else {
        du = i * rho * 2.0 * len / s;
    }
    outs[0].ok = true;
    outs[0].val = du;
    outs[1].ok = true;
    outs[1].val = du / u * 100.0;
}

static void awg_text(double s, char *out, size_t n) {
    /* nearest AWG that is not thinner than the needed cross-section */
    int best = 99;
    for (int g = 40; g >= -3; g--) {
        double d = 0.127 * pow(92.0, (36.0 - g) / 39.0);
        double area = PI_V / 4.0 * d * d;
        if (area >= s) {
            best = g;
            break;
        }
    }
    if (best == 99) {
        snprintf(out, n, ">4/0");
    } else if (best >= 1) {
        snprintf(out, n, "%d", best);
    } else {
        snprintf(out, n, "%d/0", 1 - best);
    }
}

static double size_s;

static void calc_size(void) {
    double i;
    int rc = current_of(3, 4, 2, 5, 6, &i);
    if (rc == 1) {
        return;
    }
    if (rc == 2 || i <= 0) {
        outs[0].err = "ERROR";
        outs[1].err = "ERROR";
        return;
    }
    static const double jt[2][2] = {{10.0, 7.0}, {6.0, 4.5}}; /* [material][laying] */
    double j = jt[rows[0].choice][rows[1].choice];
    size_s = i / j;
    outs[0].ok = true;
    outs[0].val = size_s;
    outs[1].ok = true;
    outs[1].val = size_s;
}

static void calc_rc(void) {
    if (!typed(0) || !typed(1)) {
        return;
    }
    double r = tv(0);
    double c = tv(1);
    if (r <= 0 || c <= 0) {
        outs[0].err = "ERROR";
        outs[1].err = "ERROR";
        outs[2].err = "ERROR";
        return;
    }
    double tau = r * c;
    outs[0].ok = true;
    outs[0].val = tau;
    outs[1].ok = true;
    outs[1].val = 1.0 / (2.0 * PI_V * tau);
    if (typed(2)) {
        outs[2].ok = true;
        outs[2].val = (1.0 - exp(-tv(2) / tau)) * 100.0;
    }
}

static void recompute(void) {
    memset(outs, 0, sizeof(outs));
    for (int i = 0; i < MAXR; i++) {
        if (rows[i].calc) {
            rows[i].calc = false;
        }
    }
    switch (cur) {
    case C_OHM:
        calc_ohm();
        break;
    case C_LED:
        calc_led();
        break;
    case C_RES:
        calc_res();
        break;
    case C_DIV:
        calc_div();
        break;
    case C_TRI:
        calc_tri();
        break;
    case C_CIR:
        calc_cir();
        break;
    case C_DROP:
        calc_drop();
        break;
    case C_SIZE:
        calc_size();
        break;
    default:
        calc_rc();
        break;
    }
}

/* ---------- number text ---------- */

/* four significant digits, trailing zeros removed */
static void fmt_num(double x, char *out, size_t n) {
    bool neg = x < 0;
    if (neg) {
        x = -x;
    }
    if (x >= 1.0e9) {
        snprintf(out, n, "OVF");
        return;
    }
    uint64_t ip = (uint64_t)x;
    int idig = 1;
    for (uint64_t t = ip; t >= 10; t /= 10) {
        idig++;
    }
    int dec = (ip == 0) ? 4 : 4 - idig;
    if (dec < 0) {
        dec = 0;
    }
    uint64_t scale = 1;
    for (int i = 0; i < dec; i++) {
        scale *= 10;
    }
    uint64_t r = (uint64_t)(x * (double)scale + 0.5);
    uint64_t ipart = r / scale;
    uint64_t fpart = r % scale;
    char b[24];
    int l = 0;
    if (neg && r != 0) {
        b[l++] = '-';
    }
    l += snprintf(b + l, sizeof(b) - (size_t)l, "%u", (unsigned int)ipart);
    if (dec > 0 && fpart != 0) {
        char fd[8];
        for (int i = dec - 1; i >= 0; i--) {
            fd[i] = (char)('0' + (int)(fpart % 10));
            fpart /= 10;
        }
        int e = dec;
        while (e > 0 && fd[e - 1] == '0') {
            e--;
        }
        b[l++] = '.';
        for (int i = 0; i < e; i++) {
            b[l++] = fd[i];
        }
    }
    b[l] = '\0';
    snprintf(out, n, "%s", b);
}

/* value with the unit chosen so that the number is from 1 to 999 where possible */
static void fmt_auto(int q, double v, char *num, size_t nn, char *unit, size_t un) {
    const struct qty *Q = &qtab[q];
    if (Q->n == 0) {
        fmt_num(v, num, nn);
        snprintf(unit, un, "%s", fixed_text(q));
        return;
    }
    double a = fabs(v);
    int u = Q->def;
    if (a != 0) {
        u = 0;
        for (int i = Q->n - 1; i >= 0; i--) {
            if (a / Q->mul[i] >= 1.0 - 1e-9) {
                u = i;
                break;
            }
        }
    }
    fmt_num(v / Q->mul[u], num, nn);
    snprintf(unit, un, "%s", Q->name[u]);
}

/* ---------- editing ---------- */

static void after_edit(int r) {
    /* I and P exclude each other in the cable calculators */
    if (cur == C_DROP) {
        if (r == 4 && typed(4)) {
            clear_row(5);
        } else if (r == 5 && typed(5)) {
            clear_row(4);
        }
    } else if (cur == C_SIZE) {
        if (r == 3 && typed(3)) {
            clear_row(4);
        } else if (r == 4 && typed(4)) {
            clear_row(3);
        }
    }
    recompute();
    fix_window();
}

static void row_digit(char ch) {
    if (sel >= row_count() || is_choice(sel)) {
        return;
    }
    struct row *w = &rows[sel];
    size_t n = strlen(w->txt);
    if (w->calc) {
        w->txt[0] = '\0';
        n = 0;
    }
    if (ch == '.') {
        if (strchr(w->txt, '.') != NULL) {
            return;
        }
        if (n == 0) {
            strcpy(w->txt, "0.");
        } else if (n < TXT_MAX) {
            w->txt[n] = '.';
            w->txt[n + 1] = '\0';
        } else {
            return;
        }
    } else if (n == 1 && w->txt[0] == '0') {
        if (ch == '0') {
            return;
        }
        w->txt[0] = ch;
    } else if (n < TXT_MAX) {
        w->txt[n] = ch;
        w->txt[n + 1] = '\0';
    } else {
        return;
    }
    w->stamp = ++seq;
    after_edit(sel);
}

static void row_bs(void) {
    if (sel >= row_count() || is_choice(sel)) {
        return;
    }
    size_t n = strlen(rows[sel].txt);
    if (n > 0) {
        rows[sel].txt[n - 1] = '\0';
        after_edit(sel);
    }
}

static void row_clear(void) {
    if (sel >= row_count() || is_choice(sel)) {
        return;
    }
    clear_row(sel);
    after_edit(sel);
}

static void open_pick(int kind, int r) {
    int n;
    const struct rdef *d = defs(cur, &n);
    pick_kind = (uint8_t)kind;
    pick_row = r;
    pick_first = 0;
    if (kind == 0) {
        const struct qty *Q = &qtab[d[r].q];
        pick_n = Q->n;
        for (int i = 0; i < pick_n; i++) {
            pick_name[i] = Q->name[i];
        }
        pick_cur = rows[r].unit;
    } else {
        int set = (kind == 2) ? CH_LED : d[r].choice;
        pick_n = cset[set].n;
        for (int i = 0; i < pick_n; i++) {
            pick_name[i] = cset[set].name[i];
        }
        pick_cur = (kind == 2) ? 0 : rows[r].choice;
    }
    if (pick_cur >= LIST_VIS) {
        pick_first = pick_cur - LIST_VIS + 1;
    }
    mode = M_PICK;
}

static int do_tap_calc(void) {
    int n;
    const struct rdef *d = defs(cur, &n);
    if (sel >= n) {
        return -1;
    }
    if (d[sel].choice != CH_NONE) {
        open_pick(1, sel);
    } else if (rows[sel].calc) {
        return -1;
    } else if (cur == C_LED && sel == 1 && !typed(1)) {
        open_pick(2, sel);
    } else if (qtab[d[sel].q].n > 0) {
        open_pick(0, sel);
    }
    return -1;
}

static void pick_confirm(void) {
    if (pick_kind == 0) {
        rows[pick_row].unit = (uint8_t)pick_cur;
    } else if (pick_kind == 1) {
        rows[pick_row].choice = (uint8_t)pick_cur;
    } else {
        strcpy(rows[pick_row].txt, led_volts[pick_cur]);
        rows[pick_row].unit = 1; /* V */
        rows[pick_row].stamp = ++seq;
    }
    mode = M_CALC;
    after_edit(pick_row);
}

static void move_list(int *c, int *f, int total, bool down) {
    if (down) {
        if (*c < total - 1) {
            (*c)++;
        }
    } else if (*c > 0) {
        (*c)--;
    }
    if (*c < *f) {
        *f = *c;
    }
    if (*c >= *f + LIST_VIS) {
        *f = *c - LIST_VIS + 1;
    }
}

static int tech_key_locked(uint8_t k) {
    int layer = -1;

    if (mode == M_LIST) {
        if (k == K_CW) {
            move_list(&list_cur, &list_first, LIST_N, true);
        } else if (k == K_CCW) {
            move_list(&list_cur, &list_first, LIST_N, false);
        } else if (k == K_TAP) {
            if (list_cur == LIST_CALC) {
                layer = 1;
            } else if (list_cur == LIST_BT) {
                layer = 4;
            } else if (list_cur == LIST_EXIT) {
                layer = 0;
            } else {
                open_calc(list_cur - 1);
            }
        } else if (k == K_HOLD) {
            layer = 0;
        }
    } else if (mode == M_PICK) {
        if (k == K_CW) {
            move_list(&pick_cur, &pick_first, pick_n, true);
        } else if (k == K_CCW) {
            move_list(&pick_cur, &pick_first, pick_n, false);
        } else if (k == K_TAP) {
            pick_confirm();
        } else if (k == K_HOLD) {
            mode = M_CALC;
        }
    } else {
        if (k <= 9) {
            row_digit((char)('0' + k));
        } else if (k == K_DOT) {
            row_digit('.');
        } else if (k == K_BS) {
            row_bs();
        } else if (k == K_CLR) {
            row_clear();
        } else if (k == K_CW) {
            if (cur == C_TRI) {
                if (sel < 5) {
                    sel++;
                }
            } else {
                int p = vis_pos(sel);
                if (p + 1 < visible_total()) {
                    sel = vis_index(p + 1);
                }
            }
            fix_window();
        } else if (k == K_CCW) {
            if (cur == C_TRI) {
                if (sel > 0) {
                    sel--;
                }
            } else {
                int p = vis_pos(sel);
                if (p > 0) {
                    sel = vis_index(p - 1);
                }
            }
            fix_window();
        } else if (k == K_TAP) {
            do_tap_calc();
        } else if (k == K_HOLD) {
            mode = M_LIST;
            list_cur = 0;
            list_first = 0;
        }
    }
    return layer;
}

int tech_key(uint8_t key) {
    TECH_LOCK();
    int layer = tech_key_locked(key);
    version++;
    TECH_UNLOCK();
    return layer;
}

uint32_t tech_version(void) {
    return version;
}

/* ---------- view ---------- */

static void line_init(struct tech_line *L, int font, int y, int h) {
    memset(L, 0, sizeof(*L));
    L->used = true;
    L->font = (uint8_t)font;
    L->y = (uint8_t)y;
    L->h = (uint8_t)h;
}

static void list_lines(struct tech_view *v, int total, int cur_i, int first_i,
                       const char *const *names) {
    int shown = total - first_i;
    if (shown > LIST_VIS) {
        shown = LIST_VIS;
    }
    for (int i = 0; i < shown; i++) {
        struct tech_line *L = &v->line[v->nlines++];
        line_init(L, 14, i * 16, 16);
        L->list = true;
        L->sel = (first_i + i == cur_i);
        snprintf(L->label, sizeof(L->label), "%s", names[first_i + i]);
    }
    if (total > LIST_VIS) {
        v->sb_h = (uint8_t)(64 * LIST_VIS / total);
        if (v->sb_h < 6) {
            v->sb_h = 6;
        }
        v->sb_y = (uint8_t)(64 * first_i / total);
    }
}

static void fill_row(struct tech_line *L, int r) {
    int n;
    const struct rdef *d = defs(cur, &n);
    snprintf(L->label, sizeof(L->label), "%s", d[r].label);
    if (d[r].choice != CH_NONE) {
        snprintf(L->num, sizeof(L->num), "%s", cset[d[r].choice].name[rows[r].choice]);
        return;
    }
    if (rows[r].calc) {
        if (rows[r].ok) {
            fmt_auto(d[r].q, rows[r].val, L->num, sizeof(L->num), L->unit, sizeof(L->unit));
        } else {
            snprintf(L->num, sizeof(L->num), "%s", rows[r].err ? rows[r].err : "-");
        }
        return;
    }
    if (typed(r)) {
        snprintf(L->num, sizeof(L->num), "%s", rows[r].txt);
        const struct qty *Q = &qtab[d[r].q];
        snprintf(L->unit, sizeof(L->unit), "%s", Q->n ? Q->name[rows[r].unit] : fixed_text(d[r].q));
    } else {
        snprintf(L->num, sizeof(L->num), "-");
    }
}

static void fill_out(struct tech_line *L, const char *label, int i, int q) {
    snprintf(L->label, sizeof(L->label), "%s", label);
    if (outs[i].ok) {
        fmt_auto(q, outs[i].val, L->num, sizeof(L->num), L->unit, sizeof(L->unit));
    } else {
        snprintf(L->num, sizeof(L->num), "%s", outs[i].err ? outs[i].err : "-");
    }
}

static void rows_lines(struct tech_view *v) {
    int vis = vis_rows();
    int total = visible_total();
    int font = 10;
    int rh = 12;
    int ytop = 0;

    switch (cur) {
    case C_OHM:
        font = 14;
        rh = 17;
        break;
    case C_DIV:
    case C_CIR:
        font = 14;
        rh = 15;
        break;
    case C_LED:
        rh = 11;
        break;
    case C_RC:
        rh = 10;
        break;
    default:
        break;
    }

    if (cur == C_TRI && sel == 5) {
        struct tech_line *L = &v->line[v->nlines++];
        line_init(L, 14, 14, 17);
        fill_out(L, "S", 0, Q_NONE);
        L = &v->line[v->nlines++];
        line_init(L, 14, 34, 17);
        fill_out(L, "P", 1, Q_NONE);
        return;
    }

    int shown = 0;
    for (int p = first; p < first + vis && p < total; p++) {
        int r = vis_index(p);
        struct tech_line *L = &v->line[v->nlines++];
        line_init(L, font, ytop + shown * rh, rh);
        L->sel = (r == sel);
        fill_row(L, r);
        shown++;
    }
    int yend = ytop + shown * rh;
    if (total > vis) {
        v->sb_h = (uint8_t)(yend * vis / total);
        if (v->sb_h < 6) {
            v->sb_h = 6;
        }
        v->sb_y = (uint8_t)(yend * first / total);
    }

    struct tech_line *L;
    switch (cur) {
    case C_LED:
        L = &v->line[v->nlines++];
        line_init(L, 14, 34, 17);
        fill_out(L, "R", 0, Q_R);
        L = &v->line[v->nlines++];
        line_init(L, 10, 51, 11);
        fill_out(L, "P", 1, Q_PW);
        break;
    case C_RES:
        L = &v->line[v->nlines++];
        line_init(L, 10, 39, 12);
        fill_out(L, "SER", 0, Q_R);
        L = &v->line[v->nlines++];
        line_init(L, 10, 51, 12);
        fill_out(L, "PAR", 1, Q_R);
        break;
    case C_DROP:
        L = &v->line[v->nlines++];
        line_init(L, 10, 50, 12);
        L->two = true;
        fill_out(L, "dU", 0, Q_U);
        if (outs[1].ok) {
            fmt_auto(Q_PCT, outs[1].val, L->num2, sizeof(L->num2), L->unit2, sizeof(L->unit2));
        } else if (outs[1].err != NULL) {
            snprintf(L->num2, sizeof(L->num2), "%s", outs[1].err);
        }
        break;
    case C_SIZE:
        L = &v->line[v->nlines++];
        line_init(L, 10, 50, 12);
        L->two = true;
        snprintf(L->label, sizeof(L->label), "S");
        if (outs[0].ok) {
            fmt_num(outs[0].val, L->num, sizeof(L->num));
            snprintf(L->unit, sizeof(L->unit), "mm2");
            char awg[8];
            awg_text(outs[1].val, awg, sizeof(awg));
            snprintf(L->num2, sizeof(L->num2), "AWG %s", awg);
        } else {
            snprintf(L->num, sizeof(L->num), "%s", outs[0].err ? outs[0].err : "-");
        }
        break;
    case C_RC:
        L = &v->line[v->nlines++];
        line_init(L, 10, 32, 10);
        fill_out(L, "tau", 0, Q_T);
        L = &v->line[v->nlines++];
        line_init(L, 10, 42, 10);
        fill_out(L, "f", 1, Q_F);
        L = &v->line[v->nlines++];
        line_init(L, 10, 52, 10);
        fill_out(L, "Vc", 2, Q_PCT);
        break;
    default:
        break;
    }
}

void tech_get_view(struct tech_view *v) {
    TECH_LOCK();
    memset(v, 0, sizeof(*v));
    v->version = version;
    if (mode == M_LIST) {
        list_lines(v, LIST_N, list_cur, list_first, list_name);
    } else if (mode == M_PICK) {
        list_lines(v, pick_n, pick_cur, pick_first, pick_name);
    } else {
        rows_lines(v);
    }
    TECH_UNLOCK();
}

#ifndef TECH_HOST_TEST
static int tech_layer_listener(const zmk_event_t *eh) {
    const struct zmk_layer_state_changed *ev = as_zmk_layer_state_changed(eh);
    if (ev != NULL && ev->state && ev->layer == TECH_LAYER) {
        TECH_LOCK();
        tech_reset();
        version++;
        TECH_UNLOCK();
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(tech_layer, tech_layer_listener);
ZMK_SUBSCRIPTION(tech_layer, zmk_layer_state_changed);
#endif
