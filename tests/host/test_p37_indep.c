/* test_p37_indep.c - Phase 3〜8b(取得と予定表・時計・天気画面・天気の取得・輝度)の「独立した」ホスト試験(テスト担当。docs/test-report.md の Phase 3〜7 の節)。
 *   コーディング担当の試験(test_wx_core / test_wx_weather / test_clk_core / test_ui_clock / test_bright_core ほか)とは別の作り方で、設計書の規則を確かめる:
 *     A  天気コード・気温の整数化・表示値の鮮度を、設計の表から別に書いた規則と、全値(気温は int16 の全 65,536 値)で突き合わせる
 *     B  日付・時刻・気温の字番号の並び: 2020-01-01〜2099-12-31 の全日 x 3 時刻を、1 日ずつ数えた暦から作った期待と突き合わせる(うるう年・月末・年末・曜日)
 *     C  天気の解析: 0.01℃ 刻みの全気温(−60.04〜60.04℃)・全 WMO コード・キーの全順列・余計なキーを、別に作った応答で
 *     D  描画の幾何: 8 種の天気 x 気温 −99〜99(+ 天気なし)の全部で、面の外・パネルの外・時刻と日付の間に 1 画素も書かない。全分(1440)・全月日曜日(2,604)の字の範囲
 *     E  予定表の独立モデル(設計 §5.7・§13.6 の文章から別に書いた状態機械)と、乱数 + 境界の時刻で動きを突き合わせる(時刻の起点 0 と 32bit の折り返し付近)
 *     F  輝度の性質(時間帯の目標・起こし・30 秒・飲み込み・cur の動き。Phase 8b)を、乱数走行で「実装を見ずに言える性質」として確かめる
 *     G  時計の同期(Date: の 1〜30 秒の逆戻りを採用しない)を 32bit の差のモデルと乱数で突き合わせる
 *     H  S-N1(離しの 3 標本)。Phase 7a では落ちる試験(SUSPECT)だったが、Phase 8b の対策で通常の試験に格上げした(--flicker で H だけ。run.sh の S48)
 *   標準 C のみ(FIT なし)。 */
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "test_framework.h"
#include "wifi_sw.h"
#include "wx_core.h"
#include "clk_core.h"
#include "clk_assets.h"
#include "stk_core.h"
#include "ui_logic.h"
#include "ui_render.h"
#include "bright_core.h"
#include "gfx.h"

#if !APP_WX_WEATHER
#error "この試験は APP_WX_WEATHER = 1(既定)で書いてある"
#endif

/* ------------------------------------------------------------ 乱数(xorshift32。再現できる) */
static uint32_t g_rs = 2463534242u;
static uint32_t rnd(void) { g_rs ^= g_rs << 13; g_rs ^= g_rs >> 17; g_rs ^= g_rs << 5; return g_rs; }
static uint32_t rnd_n(uint32_t n) { return rnd() % n; }

/* ============================================================ A */
/* 設計 §13.6 の表を、種類ごとのコードの並びとして別に書く */
static uint8_t expect_kind(uint32_t w)
{
    static const uint8_t sun[]     = { 0, 1 };
    static const uint8_t partly[]  = { 2 };
    static const uint8_t cloud[]   = { 3 };
    static const uint8_t fog[]     = { 45, 48 };
    static const uint8_t rain[]    = { 51, 53, 55, 56, 57, 61, 63, 65, 66, 67, 80, 81, 82 };
    static const uint8_t snow[]    = { 71, 73, 75, 77, 85, 86 };
    static const uint8_t thunder[] = { 95, 96, 99 };
    struct { const uint8_t *c; unsigned n; uint8_t k; } t[7] = {
        { sun, 2, 0 }, { partly, 1, 1 }, { cloud, 1, 2 }, { fog, 2, 3 }, { rain, 13, 4 }, { snow, 6, 5 }, { thunder, 3, 6 }
    };
    unsigned i, j;
    for (i = 0; i < 7; i++) { for (j = 0; j < t[i].n; j++) { if (t[i].c[j] == w) { return t[i].k; } } }
    return 7;
}

static int expect_temp(int t10)            /* 絶対値の 0.5 を遠い方へ。±99。0 は符号なし */
{
    int a = t10 < 0 ? -t10 : t10;
    int q = a / 10, r = a % 10;
    if (r >= 5) { q++; }
    if (q > 99) { q = 99; }
    return t10 < 0 ? -q : q;
}

static void t_a(void)
{
    uint32_t w;
    int t10, n_bad = 0;
    uint32_t d;
    clk_slot_t s;
    clk_view_t v;
    unsigned i, ok = 0;

    TEST("A1 clk_kind_of: 0〜99 の全コード(別に書いた表)・100〜1000・0xFFFFFFFF。名前の表");
    for (w = 0; w < 1000; w++) { if (clk_kind_of(w) != expect_kind(w)) { n_bad++; } }
    CHECK_EQ(n_bad, 0);
    CHECK_EQ(clk_kind_of(0xFFFFFFFFu), 7); CHECK_EQ(clk_kind_of(0x80000000u), 7); CHECK_EQ(clk_kind_of(256u + 3u), 7);   /* uint8 に切れて 3 になる値を使っていない */
    CHECK(strcmp(clk_kind_name(0), "sun") == 0 && strcmp(clk_kind_name(1), "partly") == 0 && strcmp(clk_kind_name(2), "cloud") == 0 &&
          strcmp(clk_kind_name(3), "fog") == 0 && strcmp(clk_kind_name(4), "rain") == 0 && strcmp(clk_kind_name(5), "snow") == 0 &&
          strcmp(clk_kind_name(6), "thunder") == 0 && strcmp(clk_kind_name(7), "unknown") == 0 && clk_kind_name(8) == NULL && clk_kind_name(255) == NULL);

    TEST("A2 clk_temp_int: int16 の全 65,536 値を、別の式(商と余り)と突き合わせる。±99 に切る。0 は符号なし(−0.4 → 0)");
    n_bad = 0;
    for (t10 = -32768; t10 <= 32767; t10++) { if (clk_temp_int((int16_t)t10) != expect_temp(t10)) { n_bad++; } }
    CHECK_EQ(n_bad, 0);
    CHECK_EQ(clk_temp_int(-4), 0); CHECK_EQ(clk_temp_int(-5), -1); CHECK_EQ(clk_temp_int(995), 99); CHECK_EQ(clk_temp_int(-995), -99); CHECK_EQ(clk_temp_int(129), 13);

    TEST("A3 clk_view_make の鮮度: (now - ok_ms) が 3,599,999ms = 新しい、3,600,000ms = 不明。ok_ms の 32bit の折り返し・基準時刻を変えても同じ。気温・種類はそのまま");
    s.have = 1; s.kind = 4; s.temp_x10 = -123;
    {
        static const uint32_t bases[] = { 0u, 1000u, 0x7FFFFFFFu, 0xFFFFFFFFu - 1000u, 0xFFFFFFFFu, 0xFFFFF000u };
        for (i = 0; i < sizeof bases / sizeof bases[0]; i++) {
            s.ok_ms = bases[i];
            for (d = 0; d < 4000u * 1000u; d += (d < 3599990u || d > 3600010u) ? 99991u : 1u) {
                bool fresh = d < 3600000u;
                clk_view_make(&v, &s, bases[i] + d, 581u, NULL);
                if ((v.have != 0) != fresh || (fresh && (v.kind != 4 || v.temp != -12)) || (!fresh && (v.kind != 7 || v.temp != 0 || v.have != 0))) { n_bad++; }
            }
        }
    }
    CHECK_EQ(n_bad, 0);
    s.ok_ms = 0u; clk_view_make(&v, &s, 3599999u, 581u, NULL); CHECK_EQ(v.have, 1);
    clk_view_make(&v, &s, 3600000u, 581u, NULL); CHECK_EQ(v.have, 0);
    clk_view_make(&v, &s, 3600999u, 581u, NULL); CHECK_EQ(v.have, 0);

    TEST("A4 clk_view_make: have = 0 / kind 範囲外のスロットは不明。clock_min は 0〜1439 か 0xFFFF(1440〜0xFFFE は 0xFFFF)。日付は範囲外なら全部 0");
    s.have = 0; s.kind = 2; s.ok_ms = 0u; clk_view_make(&v, &s, 10u, 100u, NULL); CHECK_EQ(v.have, 0); CHECK_EQ(v.kind, 7);
    s.have = 1; s.kind = 8; clk_view_make(&v, &s, 10u, 100u, NULL); CHECK_EQ(v.have, 0); CHECK_EQ(v.kind, 7);
    clk_view_make(&v, NULL, 10u, 100u, NULL); CHECK_EQ(v.have, 0); CHECK_EQ(v.kind, 7); CHECK_EQ(v.clock_min, 100);
    n_bad = 0;
    for (i = 0; i < 70000u; i++) {
        uint16_t m = (uint16_t)i, e = (m <= 1439u) ? m : 0xFFFFu;
        clk_view_make(&v, NULL, 0u, m, NULL);
        if (v.clock_min != e) { n_bad++; }
        if (i == 65535u) { break; }
    }
    CHECK_EQ(n_bad, 0);
    {
        clk_date_t dd;
        unsigned mo, da, wd;
        for (mo = 0; mo < 16; mo++) for (da = 0; da < 36; da += 1) for (wd = 0; wd < 9; wd++) {
            bool valid = mo >= 1 && mo <= 12 && da >= 1 && da <= 31 && wd <= 6;
            dd.mon = (uint8_t)mo; dd.day = (uint8_t)da; dd.wday = (uint8_t)wd;
            clk_view_make(&v, NULL, 0u, 0u, &dd);
            if (valid ? (v.mon != mo || v.day != da || v.wday != wd) : (v.mon != 0 || v.day != 0 || v.wday != 0)) { n_bad++; }
        }
    }
    CHECK_EQ(n_bad, 0);
    CHECK_EQ(sizeof(clk_view_t), 8);
    (void)ok;
}

/* ============================================================ B */
static unsigned seq_date_expect(uint8_t *o, unsigned mon, unsigned day, unsigned wd)
{
    static const uint8_t wg[7] = { 11, 10, 12, 13, 14, 15, 16 };      /* 日月火水木金土(設計 §13.4 の F20 の字番号) */
    unsigned n = 0;
    if (mon >= 10) { o[n++] = (uint8_t)(mon / 10); }
    o[n++] = (uint8_t)(mon % 10);
    o[n++] = 10;                                                      /* 月 */
    if (day >= 10) { o[n++] = (uint8_t)(day / 10); }
    o[n++] = (uint8_t)(day % 10);
    o[n++] = 11;                                                      /* 日 */
    o[n++] = 17; o[n++] = wg[wd]; o[n++] = 18; o[n++] = 35;           /* ( 曜 ) 全角空白 */
    o[n++] = 19; o[n++] = 20; o[n++] = 21;                            /* 東京都 */
    return n;
}

static void t_b(void)
{
    static const uint8_t mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    unsigned y = 1970, m = 1, d = 1, wd = 4;       /* 1970-01-01 = 木 */
    uint32_t day_no = 0;
    unsigned n_days = 0, n_bad = 0, n_bad_hm = 0;
    static const uint32_t hms[3] = { 0u, 12u * 3600u + 34u * 60u + 56u, 23u * 3600u + 59u * 60u + 59u };

    TEST("B1 日付: 1970-01-01 から 1 日ずつ数えた暦(うるう年の規則を別に書く)の 2020-01-01〜2099-12-31 の全日 x 3 時刻(0:00:00・12:34:56・23:59:59)で、wx_date_fields → clk_view_make → clk_seq_date の字番号の並びが期待と一致。時分も一致");
    for (;;) {
        if (y >= 2020u) {
            unsigned k;
            for (k = 0; k < 3; k++) {
                wx_date_t f;
                clk_view_t v;
                clk_date_t cd;
                uint8_t o[CLK_SEQ_DATE_MAX + 4], e[CLK_SEQ_DATE_MAX + 4], tseq[CLK_SEQ_TIME_MAX + 2];
                unsigned en, gn, hh, mm;

                wx_date_fields(day_no * 86400u + hms[k], &f);
                if (f.year != y || f.month != m || f.day != d || f.wday != wd) { n_bad++; }
                hh = hms[k] / 3600u; mm = (hms[k] % 3600u) / 60u;
                if (f.hour != hh || f.min != mm || f.sec != hms[k] % 60u) { n_bad_hm++; }
                cd.mon = f.month; cd.day = f.day; cd.wday = f.wday;
                clk_view_make(&v, NULL, 0u, (uint16_t)(hh * 60u + mm), &cd);
                gn = clk_seq_date(o, &v);
                en = seq_date_expect(e, m, d, wd);
                if (gn != en || memcmp(o, e, en) != 0) { n_bad++; }
                gn = clk_seq_time(tseq, &v);
                if (gn != 5 || tseq[0] != hh / 10 || tseq[1] != hh % 10 || tseq[2] != 10 || tseq[3] != mm / 10 || tseq[4] != mm % 10) { n_bad_hm++; }
            }
            n_days++;
        }
        if (y == 2099u && m == 12u && d == 31u) { break; }
        {   /* 次の日 */
            unsigned dim = mdays[m - 1];
            if (m == 2u && ((y % 4u == 0u && y % 100u != 0u) || y % 400u == 0u)) { dim = 29; }
            d++; wd = (wd + 1u) % 7u; day_no++;
            if (d > dim) { d = 1; m++; if (m > 12u) { m = 1; y++; } }
        }
    }
    CHECK_EQ(n_days, 29220);        /* 2020-01-01〜2099-12-31 = 80 年 x 365 + うるう日 20 */
    CHECK_EQ(n_bad, 0);
    CHECK_EQ(n_bad_hm, 0);

    TEST("B2 clk_seq_time: 全 1440 分(0 詰め・コロン・桁)と、1440 以上・0xFFFF の --:--。clk_seq_temp: −99〜99 の全部と天気なし");
    {
        unsigned mi, bad = 0;
        clk_view_t v;
        uint8_t o[8];
        memset(&v, 0, sizeof v);
        for (mi = 0; mi < 1440; mi++) {
            v.clock_min = (uint16_t)mi;
            if (clk_seq_time(o, &v) != 5 || o[0] != (mi / 60) / 10 || o[1] != (mi / 60) % 10 || o[2] != 10 || o[3] != (mi % 60) / 10 || o[4] != (mi % 60) % 10) { bad++; }
        }
        for (mi = 1440; mi < 65536; mi += 37) {
            v.clock_min = (uint16_t)mi;
            if (clk_seq_time(o, &v) != 5 || o[0] != 11 || o[1] != 11 || o[2] != 10 || o[3] != 11 || o[4] != 11) { bad++; }
        }
        v.clock_min = 0xFFFFu; if (clk_seq_time(o, &v) != 5 || o[0] != 11 || o[4] != 11) { bad++; }
        CHECK_EQ(bad, 0);
        bad = 0; v.have = 1;
        for (mi = 0; mi < 199; mi++) {
            int t = (int)mi - 99;
            unsigned a = (unsigned)(t < 0 ? -t : t), n = 0, g;
            uint8_t e[6];
            if (t < 0) { e[n++] = 10; }
            if (a >= 10) { e[n++] = (uint8_t)(a / 10); }
            e[n++] = (uint8_t)(a % 10);
            e[n++] = 11;
            v.temp = (int8_t)t;
            g = clk_seq_temp(o, &v);
            if (g != n || memcmp(o, e, n) != 0) { bad++; }
        }
        v.have = 0; v.temp = 55;
        if (clk_seq_temp(o, &v) != 3 || o[0] != 12 || o[1] != 12 || o[2] != 11) { bad++; }
        CHECK_EQ(bad, 0);
    }
}

/* ============================================================ C */
static unsigned build_weather(char *buf, size_t size, const char *temp_txt, int wmo, int perm, int extra, int units)
{
    /* current の 4 つのキー(time / interval / temperature_2m / weather_code)を perm 番目の並びで。extra = 余計なキー(is_day)を足す位置(−1 = なし、4 = 末尾)。units = 0 なし / 1 current の前 / 2 current の後 */
    char kv[5][64];
    int idx[4] = { 0, 1, 2, 3 };
    int a, b, c, d, p = 0, i;
    char cur[400];
    static const char *const unit_txt = "\"current_units\":{\"time\":\"iso8601\",\"interval\":\"seconds\",\"temperature_2m\":\"\xC2\xB0" "C\",\"weather_code\":\"wmo code\"}";

    for (a = 0; a < 4; a++) for (b = 0; b < 4; b++) for (c = 0; c < 4; c++) for (d = 0; d < 4; d++) {
        if (a == b || a == c || a == d || b == c || b == d || c == d) { continue; }
        if (p == perm) { idx[0] = a; idx[1] = b; idx[2] = c; idx[3] = d; }
        p++;
    }
    snprintf(kv[0], sizeof kv[0], "\"time\":\"2026-11-27T21:45\"");
    snprintf(kv[1], sizeof kv[1], "\"interval\":900");
    snprintf(kv[2], sizeof kv[2], "\"temperature_2m\":%s", temp_txt);
    snprintf(kv[3], sizeof kv[3], "\"weather_code\":%d", wmo);
    snprintf(kv[4], sizeof kv[4], "\"is_day\":1");
    strcpy(cur, "{");
    for (i = 0; i < 4; i++) {
        if (extra == i) { strcat(cur, kv[4]); strcat(cur, ","); }
        strcat(cur, kv[idx[i]]);
        if (i < 3) { strcat(cur, ","); }
    }
    if (extra == 4) { strcat(cur, ","); strcat(cur, kv[4]); }
    strcat(cur, "}");
    return (unsigned)snprintf(buf, size,
        "HTTP/1.1 200 OK\r\nDate: Fri, 27 Nov 2026 12:57:50 GMT\r\nContent-Type: application/json; charset=utf-8\r\nConnection: close\r\n\r\n"
        "{\"latitude\":35.7,\"longitude\":139.75,\"generationtime_ms\":0.02,\"utc_offset_seconds\":32400,\"timezone\":\"Asia/Tokyo\",\"elevation\":40.0,%s%s\"current\":%s%s%s}",
        (units == 1) ? unit_txt : "", (units == 1) ? "," : "", cur, (units == 2) ? "," : "", (units == 2) ? unit_txt : "");
}

static void t_c(void)
{
    char buf[1400];
    wx_result_t r;
    int h, bad = 0, perm, wmo;
    unsigned n, nchk = 0;

    TEST("C1 気温: −60.04〜60.04℃ を 0.01℃ 刻みの全部(12,009 値)で、小数 2 桁の文字列にして解析 → 0.1℃ へ絶対値の四捨五入(別の式)。3 桁目以降は無視。値の符号が負でも 0 は 0");
    for (h = -6004; h <= 6004; h++) {
        char t[32];
        int a = h < 0 ? -h : h, e;
        snprintf(t, sizeof t, "%s%d.%02d", h < 0 ? "-" : "", a / 100, a % 100);
        n = build_weather(buf, sizeof buf, t, 3, 0, -1, 1);
        e = (a + 5) / 10; if (h < 0) { e = -e; }
        memset(&r, 0xEE, sizeof r);
        if (!wx_parse_weather(buf, n, &r) || r.temp_x10 != e || r.wmo != 3 || r.kind != 2 || r.err != 0 || r.ok != 1) { bad++; if (bad < 5) { printf("  NG h=%d t=%s e=%d got=%d ok=%d err=%d\n", h, t, e, r.temp_x10, r.ok, r.err); } }
        nchk++;
    }
    CHECK_EQ(bad, 0);
    CHECK_EQ(nchk, 12009);

    TEST("C2 気温の範囲外: 60.05〜60.99・61〜99(2 桁)・100 以上(3 桁)は err = 6 で温度も天気も残さない");
    bad = 0;
    for (h = 6005; h <= 9999; h += 5) {
        char t[32];
        snprintf(t, sizeof t, "%d.%02d", h / 100, h % 100);
        n = build_weather(buf, sizeof buf, t, 3, 0, -1, 1);
        memset(&r, 0xEE, sizeof r);
        if (wx_parse_weather(buf, n, &r) || r.err != 6 || r.ok != 0 || r.temp_x10 != 0 || r.wmo != 0) { bad++; }
        snprintf(t, sizeof t, "-%d.%02d", h / 100, h % 100);
        n = build_weather(buf, sizeof buf, t, 3, 0, -1, 1);
        if (wx_parse_weather(buf, n, &r) || r.err != 6) { bad++; }
    }
    { char t[16]; strcpy(t, "100.0"); n = build_weather(buf, sizeof buf, t, 3, 0, -1, 1); if (wx_parse_weather(buf, n, &r) || r.err != 6) { bad++; }
      strcpy(t, "123"); n = build_weather(buf, sizeof buf, t, 3, 0, -1, 1); if (wx_parse_weather(buf, n, &r) || r.err != 6) { bad++; } }
    CHECK_EQ(bad, 0);

    TEST("C3 天気コード 0〜99 の全部で、kind が別の表と一致。100〜999 と負と小数は err = 6。0 詰めなしの整数のみ");
    bad = 0;
    for (wmo = 0; wmo <= 999; wmo++) {
        n = build_weather(buf, sizeof buf, "12.9", wmo, 0, -1, 1);
        memset(&r, 0xEE, sizeof r);
        if (wmo <= 99) {
            if (!wx_parse_weather(buf, n, &r) || r.wmo != wmo || r.kind != expect_kind((uint32_t)wmo) || r.temp_x10 != 129) { bad++; }
        } else if (wx_parse_weather(buf, n, &r) || r.err != 6) { bad++; }
    }
    CHECK_EQ(bad, 0);

    TEST("C4 current の中の 4 つのキーの全順列(24 通り)x 余計なキー(is_day)の位置(なし・先頭・途中・末尾)x current_units の位置(なし・current の前・current の後)。どの並びでも温度と天気コードを正しく読む");
    bad = 0;
    for (perm = 0; perm < 24; perm++) {
        int ex;
        for (ex = -1; ex <= 4; ex++) {
            int uf;
            for (uf = 0; uf < 3; uf++) {
                n = build_weather(buf, sizeof buf, "-3.4", 61, perm, ex, uf);
                memset(&r, 0xEE, sizeof r);
                if (!wx_parse_weather(buf, n, &r) || r.temp_x10 != -34 || r.wmo != 61 || r.kind != 4 || r.obs != 2145) {
                    bad++;
                    if (bad < 4) { printf("  NG perm=%d ex=%d uf=%d ok=%d err=%d temp=%d wmo=%d obs=%d\n", perm, ex, uf, r.ok, r.err, r.temp_x10, r.wmo, r.obs); }
                }
            }
        }
    }
    CHECK_EQ(bad, 0);

    TEST("C5 あらゆる長さで切った合成応答(全順列の一部 x 3 つの気温)は全長だけが成功。Date: は読める(JST = UTC + 9 時間 = 21:57:50)");
    bad = 0;
    for (perm = 0; perm < 24; perm += 5) {
        static const char *const tt[3] = { "-0.4", "12.95", "5" };
        unsigned t;
        for (t = 0; t < 3; t++) {
            unsigned len;
            n = build_weather(buf, sizeof buf, tt[t], 3, perm, 1, 1);
            for (len = 0; len < n; len++) {
                if (wx_parse_weather(buf, len, &r)) { bad++; }
                else if (r.err < 3 || r.err > 5) { bad++; }
            }
            if (!wx_parse_weather(buf, n, &r)) { bad++; }
        }
    }
    CHECK_EQ(bad, 0);
    n = build_weather(buf, sizeof buf, "12.9", 1, 0, -1, 1);
    CHECK(wx_parse_weather(buf, n, &r));
    { wx_date_t f; wx_date_fields(r.jst_s, &f);
      CHECK_EQ(f.year, 2026); CHECK_EQ(f.month, 11); CHECK_EQ(f.day, 27); CHECK_EQ(f.hour, 21); CHECK_EQ(f.min, 57); CHECK_EQ(f.sec, 50); CHECK_EQ(f.wday, 5); }

    TEST("C6 取り違えと範囲外のバイト: 天気の応答を wx_parse_http(株価)に渡すと成功しない。天気の本文の先頭を壊すと err = 5(JSON でない)");
    n = build_weather(buf, sizeof buf, "12.9", 1, 0, -1, 1);
    CHECK(!wx_parse_http(buf, n, &r)); CHECK(r.err == 5 || r.err == 3);
    {
        char *b = strstr(buf, "\r\n\r\n");
        CHECK(b != NULL);
        if (b != NULL) { b[4] = '<'; CHECK(!wx_parse_weather(buf, n, &r)); CHECK_EQ(r.err, 5); }
    }
}

/* ============================================================ D */
static uint8_t g_fb[GFX_STRIDE * GFX_H];

static void render(const clk_view_t *v) { memset(g_fb, 0x5A, sizeof g_fb); ui_render_clock(v, g_fb); }

/* 矩形 [x0,x1) x [y0,y1) の中で、添字が 0 でない画素の数 */
static unsigned ink(int x0, int x1, int y0, int y1)
{
    unsigned n = 0; int x, y;
    for (y = y0; y < y1; y++) { for (x = x0; x < x1; x++) { if (g_fb[y * GFX_STRIDE + x] != 0u) { n++; } } }
    return n;
}

static void t_d(void)
{
    clk_view_t v;
    int kind, t, x, y;
    unsigned bad = 0, nr = 0, mi, mo, da, wd;
    int tmin_x = 9999, tmax_x = -1;

    TEST("D1 描画の幾何: 8 種の天気 x 気温 −99〜99(1,592 通り)+ 天気なし。面の左 480 列を全部書く(0x5A が残らない)・右の 32 列は書かない・パネルの左右(x < 40, x >= 440)の y 168〜259 は背景のまま・パネルの下(y 260〜271)は背景のまま・パネルの上の隙間(y 160〜167)と時刻・日付の間(y 124〜131)は背景");
    memset(&v, 0, sizeof v); v.clock_min = 581; v.have = 1; v.mon = 12; v.day = 30; v.wday = 3;
    for (kind = -1; kind < 8; kind++) {
        for (t = (kind < 0 ? 0 : -99); t <= (kind < 0 ? 0 : 99); t++) {
            unsigned stray = 0;
            if (kind < 0) { v.have = 0; v.kind = 7; v.temp = 0; } else { v.have = 1; v.kind = (uint8_t)kind; v.temp = (int8_t)t; }
            render(&v);
            nr++;
            for (y = 0; y < GFX_H; y++) {
                for (x = GFX_W; x < GFX_STRIDE; x++) { if (g_fb[y * GFX_STRIDE + x] != 0x5Au) { stray++; } }
                for (x = 0; x < GFX_W; x++) { if (g_fb[y * GFX_STRIDE + x] == 0x5Au) { stray++; } }
            }
            stray += ink(0, 40, 168, 260) + ink(440, 480, 168, 260) + ink(0, 480, 260, 272) + ink(0, 480, 160, 168) + ink(0, 480, 124, 132);
            if (stray != 0u) { bad++; if (bad < 5) { printf("  NG kind=%d t=%d stray=%u\n", kind, t, stray); } }
        }
    }
    CHECK_EQ(nr, 1593);
    CHECK_EQ(bad, 0);

    TEST("D2 時刻の字: 全 1440 分で、時刻の画素は y 24〜123・x 40〜439 の中だけ(0〜161 行目に収まる)。--:-- も同じ");
    bad = 0;
    memset(&v, 0, sizeof v); v.have = 0; v.kind = 7;
    for (mi = 0; mi <= 1440; mi++) {
        v.clock_min = (uint16_t)(mi == 1440 ? 0xFFFF : mi);
        render(&v);
        if (ink(0, 480, 0, 24) != 0u || ink(0, 40, 0, 124) != 0u || ink(440, 480, 0, 124) != 0u || ink(0, 480, 124, 134) != 0u) { bad++; }
        { int xs; for (xs = 0; xs < 480; xs++) { if (ink(xs, xs + 1, 24, 124) != 0u) { if (xs < tmin_x) { tmin_x = xs; } if (xs > tmax_x) { tmax_x = xs; } } } }
    }
    CHECK_EQ(bad, 0);
    CHECK(tmin_x >= 40 && tmax_x < 440);

    TEST("D3 日付の字: 全 12 月 x 31 日 x 7 曜日(2,604 通り)で、日付の画素は y 134〜159・x 0〜479 の中。時刻の領域(y < 124)と重ならない。日付の描画は左右対称に中央");
    bad = 0;
    memset(&v, 0, sizeof v); v.clock_min = 0xFFFFu; v.have = 0; v.kind = 7;
    for (mo = 1; mo <= 12; mo++) for (da = 1; da <= 31; da++) for (wd = 0; wd < 7; wd++) {
        int lx = -1, rx = -1, xs;
        v.mon = (uint8_t)mo; v.day = (uint8_t)da; v.wday = (uint8_t)wd;
        render(&v);
        if (ink(0, 480, 132, 160) == 0u) { bad++; continue; }
        if (ink(0, 480, 160, 168) != 0u || ink(0, 480, 124, 132) != 0u) { bad++; }
        for (xs = 0; xs < 480; xs++) { if (ink(xs, xs + 1, 132, 160) != 0u) { if (lx < 0) { lx = xs; } rx = xs; } }
        if (lx < 100 || rx > 380) { bad++; }                                  /* 204 画素ほどの幅が中央にある */
    }
    CHECK_EQ(bad, 0);
}

/* ============================================================ E */
enum { MS_OFF = 0, MS_BOOT, MS_NEEDCONN, MS_FETCH, MS_IDLE, MS_WAIT };
enum { WK_CONN = 0, WK_RETRY, WK_RATE };
typedef struct {
    int st, wk, inflight, newcycle, src, net, connfail, retry_n;
    uint32_t until, t0, cn, cms;
    int pass[4], npass;
    unsigned ok, failed, noresp, cok, cfail;
} model_t;

static const int k_ord[4] = { 3, 0, 1, 2 };

static bool m_due(uint32_t now, uint32_t until) { return (uint32_t)(now - until) < 0x80000000u; }
static void m_list(model_t *m, unsigned mask)
{
    int i;
    m->npass = 0;
    for (i = 0; i < 4; i++) { if ((mask >> k_ord[i]) & 1u) { m->pass[m->npass++] = k_ord[i]; } }
}
static void m_cycle_end(model_t *m, uint32_t now)
{
    m->cn++; m->cms = now - m->t0; m->cok = m->ok & 7u; m->cfail = m->failed & 7u;
}
static void m_init(model_t *m, bool enabled, uint32_t now)
{
    memset(m, 0, sizeof *m);
    m->src = WX_SRC_BOOT;
    if (enabled) { m->st = MS_BOOT; m->net = WX_NET_CONN; m->until = now + 3000u; } else { m->st = MS_OFF; m->net = WX_NET_OFF; }
}
static int m_poll(model_t *m, uint32_t now)
{
    if (m->st == MS_BOOT && m_due(now, m->until)) { m->st = MS_NEEDCONN; }
    else if (m->st == MS_IDLE && (uint32_t)(now - m->t0) >= 600000u) { m->st = MS_FETCH; m->src = WX_SRC_TIMER; m->newcycle = 1; }
    else if (m->st == MS_WAIT && m_due(now, m->until)) {
        if (m->wk == WK_CONN) { m->st = MS_NEEDCONN; }
        else { m->st = MS_FETCH; if (m->wk == WK_RATE) { m->src = WX_SRC_TIMER; m->newcycle = 1; } else { m->src = WX_SRC_RETRY; } }
    }
    if (m->inflight) { return WX_ACT_NONE; }
    if (m->st == MS_NEEDCONN) { m->inflight = 1; return WX_ACT_CONNECT; }
    if (m->st == MS_FETCH) {
        if (m->newcycle || m->npass == 0) { m->newcycle = 0; m_list(m, 15u); m->failed = m->ok = m->noresp = 0; m->retry_n = 0; m->t0 = now; }
        m->inflight = 1;
        return WX_ACT_FETCH;
    }
    return WX_ACT_NONE;
}
static void m_done(model_t *m, int act, bool ok, unsigned http, uint32_t now)
{
    static const uint32_t kc[3] = { 60000u, 120000u, 300000u };
    int id;
    unsigned bit;
    if (!m->inflight) { return; }
    m->inflight = 0;
    if (act == WX_ACT_CONNECT) {
        if (ok) { m->connfail = 0; m->net = WX_NET_ON; m->st = MS_FETCH; m->newcycle = 1; }
        else { m->st = MS_WAIT; m->wk = WK_CONN; m->until = now + kc[m->connfail < 2 ? m->connfail : 2]; m->net = WX_NET_ERR; if (m->connfail < 2) { m->connfail++; } }
        return;
    }
    id = m->pass[0]; memmove(&m->pass[0], &m->pass[1], sizeof(int) * 3u); m->npass--;
    bit = 1u << id;
    if (ok) { m->ok |= bit; m->failed &= ~bit; m->noresp &= ~bit; m->net = WX_NET_ON; }
    else {
        m->failed |= bit;
        if (http == 0u) { m->noresp |= bit; } else { m->noresp &= ~bit; }
        if (http == 429u && id < 3) {
            int i;
            for (i = 0; i < m->npass; i++) { m->failed |= 1u << m->pass[i]; }
            m->npass = 0;
            m_cycle_end(m, now);
            m->st = MS_WAIT; m->wk = WK_RATE; m->until = now + 300000u;
            return;
        }
    }
    if (m->npass > 0) { return; }
    if (m->failed == 0u) { m_cycle_end(m, now); m->st = MS_IDLE; }
    else if (m->retry_n < 2) { m->retry_n++; m_list(m, m->failed); m->st = MS_WAIT; m->wk = WK_RETRY; m->until = now + 20000u; }
    else {
        m_cycle_end(m, now);
        if ((m->ok & 7u) == 0u && (m->noresp & 7u) == 7u) { m->net = WX_NET_ERR; m->st = MS_NEEDCONN; m->src = WX_SRC_TIMER; }
        else { m->st = MS_IDLE; }
    }
}
static int m_request(model_t *m, int src, uint32_t now)
{
    switch (m->st) {
    case MS_OFF: return WX_REQ_OFF;
    case MS_IDLE:
        if ((uint32_t)(now - m->t0) < 5000u) { return WX_REQ_IGNORED; }
        m->st = MS_FETCH; m->src = src; m->newcycle = 1; return WX_REQ_OK;
    case MS_WAIT:
        if (m->wk == WK_CONN) { m->st = MS_NEEDCONN; m->src = src; return WX_REQ_OK; }
        return (m->wk == WK_RATE) ? WX_REQ_IGNORED : WX_REQ_BUSY;
    default: return WX_REQ_BUSY;
    }
}

static unsigned run_sched(bool enabled, uint32_t start, unsigned steps, unsigned okpct, unsigned *n_cycles, unsigned *n_429, unsigned *n_reconn, unsigned *n_ign)
{
    wx_sched_t s;
    model_t m;
    uint32_t now = start;
    unsigned i, bad = 0;
    int pend = WX_ACT_NONE;

    wx_sched_init(&s, enabled, now);
    m_init(&m, enabled, now);
    for (i = 0; i < steps && bad < 8; i++) {
        uint32_t pick = rnd_n(100);
        int a_p, a_m;
        if (pick < 6) {                                  /* 境界へ進める */
            uint32_t tg[8]; unsigned nt = 0, q;
            tg[nt++] = m.until; tg[nt++] = m.until - 1u; tg[nt++] = m.until + 1u;
            tg[nt++] = m.t0 + 600000u; tg[nt++] = m.t0 + 599999u; tg[nt++] = m.t0 + 600001u; tg[nt++] = m.t0 + 5000u; tg[nt++] = m.t0 + 4999u;
            q = rnd_n(nt);
            if ((uint32_t)(tg[q] - now) < 0x40000000u) { now = tg[q]; } else { now += 1u + rnd_n(60u); }
        } else if (pick < 12) {
            static const uint32_t jmp[6] = { 20000u, 60000u, 120000u, 300000u, 600000u, 1000000u };
            now += jmp[rnd_n(6)] + rnd_n(3u) - 1u;
        } else { now += 1u + rnd_n(400u); }
        a_p = (int)wx_sched_poll(&s, now);
        a_m = m_poll(&m, now);
        if (a_p != a_m) { bad++; printf("  NG poll step=%u act %d vs model %d st=%d\n", i, a_p, a_m, m.st); continue; }
        if (a_p == WX_ACT_FETCH) {
            if (wx_sched_sym(&s) != (uint8_t)m.pass[0] || (int)wx_sched_src(&s) != m.src) { bad++; printf("  NG fetch step=%u sym %u vs %d src %d vs %d\n", i, wx_sched_sym(&s), m.pass[0], (int)wx_sched_src(&s), m.src); }
        }
        if (a_p != WX_ACT_NONE) { pend = a_p; }
        if (pend != WX_ACT_NONE && rnd_n(3u) == 0u) {
            bool ok = rnd_n(100) < okpct;
            unsigned http = ok ? 200u : (rnd_n(100) < 60u ? 0u : (rnd_n(100) < 25u ? 429u : (rnd_n(2u) ? 404u : 500u)));
            if (pend == WX_ACT_CONNECT) { http = 0u; }
            if (http == 429u) { (*n_429)++; }
            wx_sched_done(&s, (wx_act_t)pend, ok, (uint16_t)http, now);
            m_done(&m, pend, ok, http, now);
            pend = WX_ACT_NONE;
        }
        if (rnd_n(25u) == 0u) {
            int src = rnd_n(2u) ? WX_SRC_TOUCH : WX_SRC_UART;
            int rp = (int)wx_sched_request(&s, (wx_src_t)src, now), rm = m_request(&m, src, now);
            if (rp != rm) { bad++; printf("  NG request step=%u %d vs model %d (st=%d)\n", i, rp, rm, m.st); }
            if (rp == WX_REQ_IGNORED) { (*n_ign)++; }
        }
        if ((int)wx_sched_net(&s) != m.net || wx_sched_busy(&s) != (m.st == MS_NEEDCONN || m.st == MS_FETCH) || wx_sched_failed_mask(&s) != (m.failed & 7u)) {
            bad++; printf("  NG state step=%u net %d vs %d busy %d vs %d fm %u vs %u\n", i, (int)wx_sched_net(&s), m.net, wx_sched_busy(&s), (m.st == MS_NEEDCONN || m.st == MS_FETCH), wx_sched_failed_mask(&s), m.failed & 7u);
        }
        {
            const wx_cycle_t *c = wx_sched_cycle(&s);
            if (c->n != m.cn || (m.cn != 0u && (c->ms != m.cms || c->ok != m.cok || c->fail != m.cfail))) { bad++; printf("  NG cycle step=%u n %u vs %u ms %u vs %u ok %u vs %u fail %u vs %u\n", i, c->n, m.cn, c->ms, m.cms, c->ok, m.cok, c->fail, m.cfail); }
        }
        if (m.st == MS_NEEDCONN && m.cn != 0u && m.net == WX_NET_ERR) { (*n_reconn)++; }
    }
    *n_cycles += m.cn;
    return bad;
}

static void t_e(void)
{
    unsigned bad = 0, cyc = 0, n429 = 0, reconn = 0, ign = 0, k;
    static const uint32_t starts[3] = { 0u, 0xFFFFF000u, 0x7FFFFF00u };
    static const unsigned okp[3] = { 85u, 45u, 8u };

    TEST("E1 予定表の独立モデル(設計 §5.7・§13.6 の文章から書いた状態機械)との比較: 起動 → 3 秒 → 接続 → 周期(天気 3 → 0 → 1 → 2)・失敗分のやり直し 20 秒 x 2・株価の 429 = 打ち切り 300 秒(天気の 429 は普通の失敗)・全部失敗の再接続 60/120/300 秒・更新要求の返値・周期 600,000ms・5 秒の最小間隔。時刻の起点 3 通り(0・32bit の折り返し直前・2^31 付近)x 成功率 3 通り x 25 万手。境界(期限 ±1ms)へ進める手を含む");
    for (k = 0; k < 9; k++) {
        bad += run_sched(true, starts[k % 3], 250000u, okp[k / 3], &cyc, &n429, &reconn, &ign);
    }
    CHECK_EQ(bad, 0);
    CHECK(cyc > 2000u);              /* 周期が十分に回った(動かない試験で通っていない) */
    CHECK(n429 > 50u);
    CHECK(ign > 50u);
    printf("  (周期 %u 回・株価か天気の 429 を %u 回・ignored %u 回)\n", cyc, n429, ign);
    bad = 0; cyc = n429 = reconn = ign = 0;
    bad += run_sched(false, 0u, 50000u, 80u, &cyc, &n429, &reconn, &ign);
    CHECK_EQ(bad, 0);
    CHECK_EQ(cyc, 0);
}

/* ============================================================ F */
/* 実装を見ずに言える性質(Phase 8b で night_core の試験を bright_core に置き換えた): 時間帯ごとの目標・起こしの条件・30,000ms・飲み込み・cur の動き。
 * 期待は、設計 §15.3 の表をそのまま別に書いた式(下の f_table)から作り、bright_core.c の関数を呼んで作らない */
static uint8_t f_table(uint16_t clk, uint8_t night_val)        /* 朝 07:00〜09:00 = 70、昼 09:00〜17:00 = 100、夕 17:00〜22:00 = 45、夜 22:00〜07:00 = 夜の値、未同期 = 昼 */
{
    if (clk > 1439u) { return 100u; }
    if (clk >= 420u && clk < 540u) { return 70u; }
    if (clk >= 540u && clk < 1020u) { return 100u; }
    if (clk >= 1020u && clk < 1320u) { return 45u; }
    return night_val;
}

static void t_f(void)
{
    unsigned i, bad = 0, runs;
    uint32_t seeds[4] = { 1u, 77u, 12345u, 987654321u };
    static const uint8_t fpct[6] = { 0u, 0u, 5u, 20u, 50u, 100u };      /* b の強制 1〜5 */

    TEST("F0 既定の定数(設計 §15.3): 時間帯の始まり 420・540・1020・1320、値 70・100・45・5、1%/200ms、起こし 30%・30,000ms、離し 3 標本");
    CHECK_EQ(APP_BRIGHT_T_MORN, 420); CHECK_EQ(APP_BRIGHT_T_DAY, 540); CHECK_EQ(APP_BRIGHT_T_EVE, 1020); CHECK_EQ(APP_BRIGHT_T_NIGHT, 1320);
    CHECK_EQ(APP_BRIGHT_V_MORN, 70); CHECK_EQ(APP_BRIGHT_V_DAY, 100); CHECK_EQ(APP_BRIGHT_V_EVE, 45); CHECK_EQ(APP_BRIGHT_V_NIGHT, 5);
    CHECK_EQ(APP_BRIGHT_SLEW_MS, 200); CHECK_EQ(APP_BRIGHT_WAKE_PCT, 30); CHECK_EQ(APP_BRIGHT_WAKE_MS, 30000); CHECK_EQ(BRIGHT_REL_N, 3);

    TEST("F1 輝度の性質(乱数走行 4 x 40 万手。夜 5% と夜 0% の 2 通り): ① target = 起こし中なら 30、そうでなければ(自動 = 時間帯の表 / 強制 = 0・5・20・50・100)② 完全消灯の目標(0%)で起こしていない最初の押下は必ず飲み込まれ、渡された押下の時点で飲み込み中ではない ③ 目標が 0 でなければ(飲み込み中を除き)押下は必ず渡る ④ 起こしは最後の押下の標本から 29,999ms は続き(目標 0 のまま)30,000ms で終わる ⑤ TARGET のビット ⇔ 目標が変わった(または b)⑥ cur は 0 か 5〜100、即時(起こし・b)以外は 1 刻み(5 ↔ 0 は 1 段)");
    for (runs = 0; runs < 4; runs++) {
        bright_t n;
        uint32_t now = (runs & 1u) ? 0xFFFE0000u : 0u, last_press = 0u;
        uint16_t clk = 600u;
        uint8_t nv = (runs >= 2u) ? 0u : 5u, mbase = 100u;
        bool woke = false, cancelled = false, pressed = false;
        g_rs = seeds[runs];
        bright_init(&n);
        n.val[3] = nv;
        for (i = 0; i < 400000u && bad < 8u; i++) {
            uint32_t r = rnd_n(1000u);
            bool passed, forced_now = false, was_awake, dark_unwoken, tchg, cchg;
            uint8_t prev_cur, prev_target, chg;
            now += 10u;
            if (r < 4u) { clk = (uint16_t)rnd_n(1440u); }
            else if (r < 6u) { clk = 0xFFFFu; }
            else if (r < 14u) { static const uint16_t edge[8] = { 419u, 420u, 539u, 540u, 1019u, 1020u, 1319u, 1320u }; clk = edge[rnd_n(8u)]; }
            if (r >= 14u && r < 30u) { now += (rnd_n(2u) ? 29990u : 29999u) + rnd_n(3u); }           /* 30 秒の境目へ */
            if (rnd_n(40u) == 0u) { pressed = !pressed; }
            if (rnd_n(5000u) == 0u) { bright_force_next(&n); forced_now = true; }
            was_awake = n.awake != 0u;
            dark_unwoken = (mbase == 0u) && !was_awake && (n.swallow == 0u);
            passed = bright_filter(&n, pressed, now);
            if (pressed) {
                if (passed && dark_unwoken) { bad++; printf("  NG ② 目標 0%% の押下が渡った i=%u\n", i); }                          /* 完全消灯中の最初の押下は飲み込む */
                if (dark_unwoken && !n.awake) { bad++; printf("  NG ② 起こしていない i=%u\n", i); }
                if ((mbase != 0u) && (n.swallow == 0u) && !passed) { bad++; printf("  NG ③ 目標 %u の押下が飲み込まれた i=%u\n", mbase, i); }
                if (n.awake) { last_press = now; woke = true; cancelled = false; }
            }
            if (!pressed && !passed && (n.swallow == 0u)) { bad++; printf("  NG 離した標本が渡らない(飲み込み中でないのに)i=%u\n", i); }
            prev_cur = n.cur; prev_target = n.target;
            chg = bright_update(&n, now, clk);
            mbase = (n.force != 0u) ? fpct[n.force] : f_table(clk, nv);
            if (mbase != 0u) { cancelled = true; }                                                        /* 目標が 0 でなくなった(起こしは不要になって終わってよい) */
            tchg = (n.target != prev_target) || forced_now;
            cchg = n.cur != prev_cur;
            if (((chg & BR_CHG_TARGET) != 0u) != tchg) { bad++; printf("  NG ⑤ TARGET ビット i=%u\n", i); }
            if (((chg & BR_CHG_CUR) != 0u) != cchg) { bad++; printf("  NG ⑤ CUR ビット i=%u\n", i); }
            if (((chg & BR_CHG_REACH) != 0u) && (n.cur != n.target)) { bad++; printf("  NG ⑤ REACH なのに cur != target i=%u\n", i); }
            /* ④ 起こしの長さ */
            if (woke && !cancelled) {
                uint32_t el = now - last_press;
                if (el < 30000u && !n.awake) { bad++; printf("  NG ④ 起こしが早く終わった el=%u i=%u\n", (unsigned)el, i); }
            }
            if (n.awake && (now - last_press) >= 30000u) { bad++; printf("  NG ④ 起こしが 30,000ms を超えて続いた i=%u\n", i); }
            /* ① 目標 */
            if (n.target != (n.awake ? 30u : mbase)) { bad++; printf("  NG ① target=%u awake=%d mbase=%u clk=%u force=%u i=%u\n", n.target, n.awake, mbase, clk, n.force, i); }
            /* ⑥ cur */
            if (!((n.cur == 0u) || ((n.cur >= 5u) && (n.cur <= 100u)))) { bad++; printf("  NG ⑥ cur=%u i=%u\n", n.cur, i); }
            if (!(forced_now || (!was_awake && n.awake)) && cchg) {
                int d = (int)n.cur - (int)prev_cur;
                if (!((d == 1) || (d == -1) || ((prev_cur == 5u) && (n.cur == 0u)) || ((prev_cur == 0u) && (n.cur == 5u)))) { bad++; printf("  NG ⑥ cur が飛んだ %u → %u i=%u\n", prev_cur, n.cur, i); }
            }
        }
    }
    CHECK_EQ(bad, 0);

    TEST("F2 時間帯の全探索: 全 65,536 値(0〜1439 = 時間帯、1440〜65535 = 未同期)で、別に書いた式(f_table と同じ境界)と一致");
    bad = 0;
    {
        unsigned m;
        for (m = 0; m < 65536u; m++) {
            bright_t b2;
            bright_init(&b2);
            b2.val[3] = 0u;                                          /* 夜 = 0 にして、夜と他を区別する */
            (void)bright_update(&b2, 10u, (uint16_t)m);
            if (b2.target != f_table((uint16_t)m, 0u)) { bad++; }
        }
    }
    CHECK_EQ(bad, 0);
}

/* ============================================================ G */
static void t_g(void)
{
    unsigned i, bad = 0, adopted = 0, rejected = 0;
    uint32_t seed_ms[3] = { 0u, 0xFFFFFC00u, 0x80000000u };
    unsigned run;

    TEST("G1 時計の同期(設計 §5.9。Date: の逆戻りの棄却 1〜30 秒): 乱数の同期列(進み・同じ・1〜40 秒の遅れ)を、別の式(32bit の差)のモデルと突き合わせる。ms の起点 3 通り(0・折り返し直前・2^31)。wx_clock_now / wx_clock_min が一致");
    for (run = 0; run < 3; run++) {
        wx_clock_t k;
        uint32_t m_base_s = 0u, m_base_ms = 0u;
        bool m_sync = false;
        uint32_t ms = seed_ms[run];
        g_rs = 424242u + run;
        wx_clock_init(&k);
        for (i = 0; i < 300000u && bad < 8u; i++) {
            uint32_t first_ms, jst, s_p;
            bool q;
            ms += 1u + rnd_n(120000u);
            first_ms = ms;
            if (!m_sync || rnd_n(10u) == 0u) { jst = 1795000000u + rnd_n(100000u); }     /* 初回・大きなずれ(遅れも進みも) */
            else {
                uint32_t cur = m_base_s + (uint32_t)(first_ms - WX_SYNC_BIAS_MS - m_base_ms) / 1000u;
                uint32_t r = rnd_n(100u);
                if (r < 30u) { jst = cur + rnd_n(5u); }                              /* 進み・同じ */
                else if (r < 90u) { jst = cur - (1u + rnd_n(40u)); }                 /* 1〜40 秒の遅れ(境界 30・31 を含む) */
                else { jst = cur - rnd_n(2u) * 30u - rnd_n(3u) + 1u; }
            }
            /* モデル */
            if (!m_sync) { m_sync = true; m_base_s = jst; m_base_ms = first_ms - WX_SYNC_BIAS_MS; adopted++; }
            else {
                uint32_t cur = m_base_s + (uint32_t)(first_ms - WX_SYNC_BIAS_MS - m_base_ms) / 1000u;
                int64_t late = (int64_t)cur - (int64_t)jst;
                if (late >= 1 && late <= 30) { rejected++; }
                else { m_base_s = jst; m_base_ms = first_ms - WX_SYNC_BIAS_MS; adopted++; }
            }
            wx_clock_sync(&k, jst, first_ms);
            ms += rnd_n(3000u);
            q = wx_clock_now(&k, ms, &s_p);
            if (!q || s_p != m_base_s + (uint32_t)(ms - m_base_ms) / 1000u) { bad++; printf("  NG now i=%u run=%u\n", i, run); }
            if (wx_clock_min(&k, ms) != (uint16_t)((s_p % 86400u) / 60u)) { bad++; printf("  NG min i=%u\n", i); }
        }
    }
    CHECK_EQ(bad, 0);
    CHECK(adopted > 1000u && rejected > 1000u);
}

/* ============================================================ H(Phase 7a の SUSPECT-1 = テスト担当の指摘 S-N1 を、Phase 8b の対策で通常の試験に格上げした) */
/* 設計 §15.6: 起こした押下の離しは、押下なしの標本が連続 3 つ(ui_update の UI_TAP_UP_N と同じ)で確定する。
 * 起こしの押下の途中でタッチが 1〜2 標本だけ途切れても、続きの押下が「普通のタップ」になって更新要求・画面の切り替えを起こさない。 */
static unsigned run_flicker(unsigned gap)
{
    bright_t n;
    ui_t u;
    uint32_t now = 100000u;
    unsigned i, taps = 0;
    ui_ev_t ev;
    const unsigned total = 5u + gap + 5u + 6u;

    bright_init(&n);
    n.val[3] = 0u;                                                      /* 夜 0% */
    ui_init(&u, now);
    {
        nav_sample_t up0;
        memset(&up0, 0, sizeof up0);
        for (i = 0; i < UI_ARM_N; i++) { now += 10u; ui_update(&u, &up0, now); }   /* 8c: 固着ガード(押されていない標本が連続 3 つ)。起動後に離れている状態にする */
    }
    (void)bright_update(&n, now, 1400u);                                /* 23:20 = 夜。目標 0% */
    for (i = 0; i < total; i++) {
        nav_sample_t s;
        bool pressed = (i < 5u) || (i >= 5u + gap && i < 5u + gap + 5u);
        const nav_sample_t *real = &s;
        now += 10u;
        memset(&s, 0, sizeof s);
        s.pressed = pressed; s.points = pressed ? 1u : 0u; s.x = 100u; s.y = 100u;
        if (!bright_filter(&n, s.pressed, now)) { real = NULL; }
        (void)bright_update(&n, now, 1400u);
        ui_update(&u, real, now);
        while (ui_event_pop(&u, &ev)) { taps++; }
    }
    return taps;
}

static void t_h(void)
{
    unsigned g, taps;

    TEST("H S-N1 目標 0% で起こした押下の途中で、タッチが 1〜2 標本だけ途切れても、続きの押下を「普通のタップ」にしない(設計 §15.6)。途切れなし・1・2 標本 = 更新要求のタップ 0 回");
    for (g = 0; g <= 2; g++) {
        taps = run_flicker(g);
        printf("  途切れ %u 標本: 更新要求のタップ %u 回(期待 0)\n", g, taps);
        CHECK_EQ(taps, 0);
    }
    TEST("H S-N1 対照: 3 標本以上の途切れは別の押下(起きている間の普通のタップ。1 回)");
    taps = run_flicker(3u);
    CHECK_EQ(taps, 1);
    taps = run_flicker(4u);
    CHECK_EQ(taps, 1);
}

int main(int argc, char **argv)
{
    if ((argc > 1) && (strcmp(argv[1], "--flicker") == 0)) {            /* run.sh の S48: S-N1 の対策(離しの 3 標本)だけを単独で見る */
        t_h();
        TEST_REPORT("test_p37_indep --flicker");
    }
    t_a();
    t_b();
    t_c();
    t_d();
    t_e();
    t_f();
    t_g();
    t_h();
    TEST_REPORT("test_p37_indep");
}
