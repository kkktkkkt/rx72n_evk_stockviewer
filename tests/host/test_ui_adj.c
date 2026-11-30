/* test_ui_adj.c - 輝度調整画面の描画(src/app/ui_adj.c + ui_render.c の分岐 + gfx.c + 生成データ adj_data.c)のホスト試験。docs/design.md §15.10 の H-B6。
 *   ① 全画素を書く(面を 0x00 と 0xFF で埋めて描き、左 480 列が一致)
 *   ② 面の外・列 480〜511・面の前後の番兵に 1 バイトも書かない
 *   ③ 8 状態(A0〜A7)で、使う添字が ADJ_USED_N 未満。パレットの未使用の添字は地(BG)と同じ色
 *   ④ 8 状態の CRC-32(ゴールデン。Python のプレビューと 0 バイト差の描画の CRC。--golden で表を出す)
 *   ⑤ Python のプレビュー(gen_adjust_assets.py --emit-c8)との突き合わせは run.sh(fb_hostrender の cmp)で行う。ここでは状態ファイルを読んで同じ描画になることだけ見る
 *   ⑥ 部品の見え方: 数値の桁(5% / 45% / 100%)・無効色・押下色・今の時間帯の帯・選択の枠・確認のプレビューの色・バーの幅(値 x 64 / 100)
 *   ⑦ 行のラベル(時間帯の目安)の幅: 最大(夕 17〜22時)の右端が 138px で、ラベルの当たり判定(x < 144)と「−」ボタン(x >= 152)の手前に収まる
 *   ⑧ ui_render の分岐(調整画面 = ui_render_adj と同じ)・ui_pal_id / ui_pal_ptr(9)・NULL 引数
 * 使い方: test_ui_adj <states_dir> [--golden] */
#define HOSTRENDER_NO_MAIN
#include "../../tools/fb_hostrender.c"
#include <stddef.h>
#include "test_framework.h"

#define NPX ((size_t)GFX_STRIDE * GFX_H)
#define GUARD (1024u)
#define N_STATES (8u)

static uint8_t g_mem[GUARD + NPX + GUARD];
static const char *g_dir;

static uint32_t crc32_of(const uint8_t *fb)
{
    uint32_t c = 0xFFFFFFFFu;
    size_t r, x, k;

    for (r = 0u; r < GFX_H; r++) {
        for (x = 0u; x < GFX_W; x++) {
            c ^= fb[r * GFX_STRIDE + x];
            for (k = 0u; k < 8u; k++) {
                c = (c >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(c & 1u)));
            }
        }
    }
    return ~c;
}

static int load_a(unsigned n, adj_view_t *v)
{
    char path[512];
    ui_t u;
    int rc;

    snprintf(path, sizeof(path), "%s/A%u.state", g_dir, n);
    ui_init(&u, 0u);
    rc = hostrender_load_ui(&u, path);
    *v = u.aview;
    if (u.screen != (uint8_t)UI_SCR_ADJ) { rc = 3; }
    return rc;
}

static void render_a(const adj_view_t *v, uint8_t *fb)
{
    ui_t u;

    ui_init(&u, 0u);
    ui_set_adj(&u, v);
    ui_set_screen(&u, UI_SCR_ADJ, 0u);
    ui_render(&u, fb);
}

/* 8 状態の CRC-32(ゴールデン。Python のプレビューと 0 バイト差の描画の CRC)。--golden で作り直す */
static const uint32_t GOLDEN[N_STATES] = {
    0xC20E6741u,
    0x621072EBu,
    0x15DBB548u,
    0x5C596AD0u,
    0x31E91A77u,
    0x9D170548u,
    0xA4085D13u,
    0xE5DC5223u,
};

static int hint_right_edge(const uint8_t *fb, int row)    /* 行 row の目安(x 50〜151)のうち、地(ROW)以外の画素がある一番右の x(なければ -1) */
{
    int y, x, best = -1;
    int y0 = ADJ_ROW_Y + (ADJ_ROW_PITCH * row);

    for (y = y0 + 8; y < y0 + 44; y++) {
        for (x = 50; x < 152; x++) {
            if (fb[(size_t)y * GFX_STRIDE + (size_t)x] != (uint8_t)ADJ_I_ROW) { if (x > best) { best = x; } }
        }
    }
    return best;
}

static unsigned count_idx(const uint8_t *fb, int x0, int y0, int w, int h, uint8_t idx)
{
    int x, y;
    unsigned n = 0u;

    for (y = y0; y < y0 + h; y++) {
        for (x = x0; x < x0 + w; x++) {
            if (fb[(size_t)y * GFX_STRIDE + (size_t)x] == idx) { n++; }
        }
    }
    return n;
}

#define PX(fb, x, y) ((fb)[(size_t)(y) * GFX_STRIDE + (size_t)(x)])

int main(int argc, char **argv)
{
    static uint8_t fa[NPX], fb2[NPX], ref[NPX];
    unsigned n, k;
    int golden = 0;
    adj_view_t v;
    ui_t u;

    if (argc < 2) { fprintf(stderr, "usage: test_ui_adj <states_dir> [--golden]\n"); return 2; }
    g_dir = argv[1];
    for (k = 2u; (int)k < argc; k++) { if (!strcmp(argv[k], "--golden")) { golden = 1; } }

    TEST("H-B6 ① 全画素を書く / ② 面の外・右の 32 列・前後の番兵に書かない(A0〜A7)");
    for (n = 0u; n < N_STATES; n++) {
        size_t r, c, i;
        int ok_full = 1, ok_guard = 1, ok_right = 1;

        CHECK_EQ(load_a(n, &v), 0);
        memset(fa, 0x00, NPX); memset(fb2, 0xFF, NPX);
        render_a(&v, fa);
        render_a(&v, fb2);
        for (r = 0u; r < GFX_H; r++) {
            for (c = 0u; c < GFX_W; c++) {
                if (fa[r * GFX_STRIDE + c] != fb2[r * GFX_STRIDE + c]) { ok_full = 0; }
            }
            for (c = GFX_W; c < GFX_STRIDE; c++) {
                if ((fa[r * GFX_STRIDE + c] != 0x00u) || (fb2[r * GFX_STRIDE + c] != 0xFFu)) { ok_right = 0; }
            }
        }
        memset(g_mem, 0xA5, sizeof(g_mem));
        memset(&g_mem[GUARD], 0x00, NPX);
        render_a(&v, &g_mem[GUARD]);
        for (i = 0u; i < GUARD; i++) {
            if ((g_mem[i] != 0xA5u) || (g_mem[GUARD + NPX + i] != 0xA5u)) { ok_guard = 0; }
        }
        for (r = 0u; r < GFX_H; r++) {
            for (c = 0u; c < GFX_W; c++) {
                if (g_mem[GUARD + r * GFX_STRIDE + c] != fa[r * GFX_STRIDE + c]) { ok_guard = 0; }
            }
        }
        CHECK(ok_full); CHECK(ok_right); CHECK(ok_guard);
    }

    TEST("H-B6 ③ 使う添字が ADJ_USED_N 未満(8 状態 + 全部の組み合わせの抜き取り)。パレットの未使用の添字は地と同じ色");
    {
        size_t r, c;
        unsigned mx = 0u, bad = 0u;
        unsigned i, p;
        static const uint8_t vals[] = { 5u, 45u, 100u, 0u };
        for (n = 0u; n < N_STATES; n++) {
            load_a(n, &v);
            memset(fa, 0xFF, NPX);
            render_a(&v, fa);
            for (r = 0u; r < GFX_H; r++) { for (c = 0u; c < GFX_W; c++) { if (fa[r * GFX_STRIDE + c] > mx) { mx = fa[r * GFX_STRIDE + c]; } } }
        }
        for (p = 0u; p < 11u; p++) {                          /* 押下のボタン(なし・0〜9)ごと、プレビューあり・なし、値 4 通り */
            for (i = 0u; i < 4u; i++) {
                memset(&v, 0, sizeof v);
                v.v[0] = vals[i]; v.v[1] = vals[(i + 1u) & 3u]; v.v[2] = vals[(i + 2u) & 3u]; v.v[3] = vals[(i + 3u) & 3u];
                if (v.v[0] == 0u) { v.v[0] = 5u; }
                if (v.v[1] == 0u) { v.v[1] = 5u; }
                if (v.v[2] == 0u) { v.v[2] = 5u; }
                v.cur = (uint8_t)(i & 3u); v.sel = (uint8_t)((i + 1u) & 3u); v.pressed = (p == 10u) ? 255u : (uint8_t)p; v.preview = (uint8_t)(p & 1u);
                memset(fa, 0xFF, NPX);
                render_a(&v, fa);
                for (r = 0u; r < GFX_H; r++) { for (c = 0u; c < GFX_W; c++) { if (fa[r * GFX_STRIDE + c] >= (uint8_t)ADJ_USED_N) { bad++; } } }
            }
        }
        CHECK(mx < (unsigned)ADJ_USED_N);
        CHECK_EQ(bad, 0);
        for (i = (unsigned)ADJ_USED_N; i < 256u; i++) { CHECK_EQ(adj_pal[i], adj_pal[ADJ_I_BG]); }
        CHECK_EQ((adj_pal[ADJ_I_BG] >> 24), 0xFF);
        for (i = 0u; i < 256u; i++) { if ((adj_pal[i] >> 24) != 0xFFu) { bad++; } }
        CHECK_EQ(bad, 0);
    }

    TEST("H-B6 ④ 8 状態の CRC-32(ゴールデン)");
    for (n = 0u; n < N_STATES; n++) {
        uint32_t crc;
        CHECK_EQ(load_a(n, &v), 0);
        memset(fa, 0xFF, NPX);
        render_a(&v, fa);
        crc = crc32_of(fa);
        if (golden) { printf("    0x%08Xu,\n", (unsigned)crc); } else { CHECK(crc == GOLDEN[n]); }
    }

    TEST("H-B6 ⑥ 数値の桁(5% / 45% / 100%)・無効色・押下色・帯・枠・確認の色・バーの幅(A0 = 70 / 100 / 45 / 5)");
    CHECK_EQ(load_a(0u, &v), 0);
    memset(fa, 0xFF, NPX);
    render_a(&v, fa);
    {
        int y0;
        unsigned i;
        static const unsigned W[4] = { 44u, 64u, 28u, 3u };   /* 70 → 44(70 x 64 / 100 = 44.8 の切り捨て)、100 → 64、45 → 28(28.8)、5 → 3(3.2) */
        for (i = 0u; i < 4u; i++) {
            y0 = ADJ_ROW_Y + (ADJ_ROW_PITCH * (int)i);
            CHECK_EQ(count_idx(fa, ADJ_BAR_X, y0 + ADJ_BAR_Y + 6, ADJ_BAR_W, 1, (uint8_t)ADJ_I_BAR), W[i]);       /* バーの中央の行の塗りの幅 */
            CHECK_EQ(count_idx(fa, ADJ_BAR_X, y0 + ADJ_BAR_Y + 6, ADJ_BAR_W, 1, (uint8_t)ADJ_I_BARBG), 64u - W[i]);
            CHECK_EQ(PX(fa, 156, y0 + 10), (uint8_t)ADJ_I_BTN);                                                    /* 「−」: A0 は全行が下げられる(夜 5% は 0% まで)ので有効 */
        }
        CHECK_EQ(PX(fa, 156, ADJ_ROW_Y + (ADJ_ROW_PITCH * 3) + 10), (uint8_t)ADJ_I_BTN);                           /* 夜 5% の「−」は有効 */
        CHECK_EQ(PX(fa, 328, ADJ_ROW_Y + ADJ_ROW_PITCH + 10), (uint8_t)ADJ_I_DIS);                                  /* 昼 100% の「+」は無効 */
        CHECK_EQ(PX(fa, 328, ADJ_ROW_Y + 10), (uint8_t)ADJ_I_BTN);
        CHECK_EQ(PX(fa, 12, ADJ_ROW_Y + ADJ_ROW_PITCH + 10), (uint8_t)ADJ_I_ACC);                                    /* 今の時間帯(昼)の帯 */
        CHECK_EQ(PX(fa, 12, ADJ_ROW_Y + 10), (uint8_t)ADJ_I_ROW);
        CHECK_EQ(PX(fa, 100, ADJ_ROW_Y + ADJ_ROW_PITCH), (uint8_t)ADJ_I_SEL);                                       /* 選択行(昼)の枠(上) */
        CHECK_EQ(PX(fa, 100, ADJ_ROW_Y), (uint8_t)ADJ_I_ROW);
        CHECK_EQ(PX(fa, 240, 20), (uint8_t)ADJ_I_OK);                                                               /* 確認(通常) */
        CHECK_EQ(PX(fa, 366, 20), (uint8_t)ADJ_I_BACK);
        CHECK_EQ(PX(fa, 5, 5), (uint8_t)ADJ_I_HDR);
        CHECK_EQ(PX(fa, 5, 100), (uint8_t)ADJ_I_BG);                                                                /* 行の外(x 0〜7)は地 */
        CHECK_EQ(PX(fa, 240, 46), (uint8_t)ADJ_I_BG);                                                               /* ヘッダーと行の隙間(y 44〜47)は地 */
    }
    CHECK_EQ(load_a(5u, &v), 0);                              /* A5: 夕の「+」を押下中 */
    memset(fa, 0xFF, NPX);
    render_a(&v, fa);
    CHECK_EQ(PX(fa, 328, ADJ_ROW_Y + (ADJ_ROW_PITCH * 2) + 10), (uint8_t)ADJ_I_BTN_ON);
    CHECK_EQ(PX(fa, 328, ADJ_ROW_Y + 10), (uint8_t)ADJ_I_BTN);
    CHECK_EQ(load_a(6u, &v), 0);                              /* A6: プレビュー中 = 確認が明るい */
    memset(fa, 0xFF, NPX);
    render_a(&v, fa);
    CHECK_EQ(PX(fa, 240, 20), (uint8_t)ADJ_I_OK_ON);
    CHECK_EQ(load_a(2u, &v), 0);                              /* A2: 夜 0%(「−」が無効) */
    memset(fa, 0xFF, NPX);
    render_a(&v, fa);
    CHECK_EQ(PX(fa, 156, ADJ_ROW_Y + (ADJ_ROW_PITCH * 3) + 10), (uint8_t)ADJ_I_DIS);
    CHECK_EQ(count_idx(fa, ADJ_BAR_X, ADJ_ROW_Y + (ADJ_ROW_PITCH * 3) + ADJ_BAR_Y + 6, ADJ_BAR_W, 1, (uint8_t)ADJ_I_BAR), 0u);          /* 0% のバーは塗りなし */
    CHECK_EQ(load_a(7u, &v), 0);                              /* A7: 時刻未同期 = 今の時間帯の帯なし */
    memset(fa, 0xFF, NPX);
    render_a(&v, fa);
    CHECK_EQ(count_idx(fa, ADJ_ROW_X, ADJ_ROW_Y, ADJ_BAND_W, 224, (uint8_t)ADJ_I_ACC), 0u);
    memset(&v, 0, sizeof v);                                   /* 戻る・確認の押下 */
    v.v[0] = 70u; v.v[1] = 100u; v.v[2] = 45u; v.v[3] = 5u; v.cur = 1u; v.sel = 1u;
    v.pressed = (uint8_t)ADJ_BTN_BACK;
    memset(fa, 0xFF, NPX); render_a(&v, fa);
    CHECK_EQ(PX(fa, 366, 20), (uint8_t)ADJ_I_BACK_ON); CHECK_EQ(PX(fa, 240, 20), (uint8_t)ADJ_I_OK);
    v.pressed = (uint8_t)ADJ_BTN_OK;
    memset(fa, 0xFF, NPX); render_a(&v, fa);
    CHECK_EQ(PX(fa, 240, 20), (uint8_t)ADJ_I_OK_ON); CHECK_EQ(PX(fa, 366, 20), (uint8_t)ADJ_I_BACK);

    TEST("H-B6 ⑥ 数値の桁: 5% = 2 字、45% = 3 字、100% = 4 字(数値の領域の字の数が桁に応じて増え、中央 x = 270 のまわりに置かれる)");
    {
        int x, minx, maxx;
        unsigned i;
        memset(&v, 0, sizeof v);
        v.v[0] = 5u; v.v[1] = 45u; v.v[2] = 100u; v.v[3] = 10u; v.cur = 4u; v.sel = 0u; v.pressed = 255u;
        memset(fa, 0xFF, NPX); render_a(&v, fa);
        for (i = 0u; i < 3u; i++) {                            /* 行 0 = 5%、行 1 = 45%、行 2 = 100% */
            int yy, yb = ADJ_ROW_Y + (ADJ_ROW_PITCH * (int)i);
            minx = 999; maxx = -1;
            for (yy = yb + 8; yy < yb + 46; yy++) {
                for (x = 226; x < 320; x++) {
                    if (PX(fa, x, yy) != (uint8_t)ADJ_I_ROW) { if (x < minx) { minx = x; } if (x > maxx) { maxx = x; } }
                }
            }
            CHECK(maxx > minx);
            CHECK((minx + maxx) / 2 >= 262 && (minx + maxx) / 2 <= 278);          /* 中央 270 のまわり(字の外接矩形の中心) */
            CHECK(maxx - minx + 1 >= (int)(i * 14u + 38u) - 6 && maxx - minx + 1 <= (int)(i * 18u + 64u));
        }
    }

    TEST("H-B6 ⑦ 行のラベル(時間帯の目安): 4 行とも右端 x <= 138(夕 17〜22時 = 最大 138)で、当たり判定(x < 144)と「−」ボタン(x >= 152)の手前に収まる");
    {
        int e0, e1, e2, e3;
        CHECK_EQ(load_a(0u, &v), 0);
        memset(fa, 0xFF, NPX); render_a(&v, fa);
        e0 = hint_right_edge(fa, 0); e1 = hint_right_edge(fa, 1); e2 = hint_right_edge(fa, 2); e3 = hint_right_edge(fa, 3);
        CHECK(e0 > 50); CHECK(e1 > 50); CHECK(e2 > 50); CHECK(e3 > 50);
        CHECK(e0 <= 138); CHECK(e1 <= 138); CHECK(e2 <= 138); CHECK(e3 <= 138);
        CHECK(e2 > e0 && e2 > e1);                             /* 夕 17〜22時 が最大 */
        CHECK(e2 >= 125);                                      /* 20px 4 字 + 数字 4 つ(幅 116) */
        CHECK(e2 < 144);
        CHECK(e2 < ADJ_MINUS_X);
    }

    TEST("H-B6 ⑧ ui_render の分岐: 調整画面 = ui_render_adj と同じ。ui_pal_id = 9、ui_pal_ptr(9) = adj_pal、既存のパレット番号は変わらない。NULL は何もしない");
    CHECK_EQ(load_a(1u, &v), 0);
    memset(fa, 0xFF, NPX); render_a(&v, fa);
    memset(ref, 0xFF, NPX); ui_render_adj(&v, ref);
    CHECK(memcmp(fa, ref, NPX) == 0);
    ui_init(&u, 0u);
    ui_set_screen(&u, UI_SCR_ADJ, 0u);
    CHECK_EQ(ui_pal_id(&u), 9);
    CHECK(ui_pal_ptr(9u) == adj_pal);
    CHECK(ui_pal_ptr(0u) == ui_pal);
    CHECK(ui_pal_ptr(1u) == clk_pal[0]); CHECK(ui_pal_ptr(8u) == clk_pal[7]);
    CHECK(ui_pal_ptr(10u) == ui_pal); CHECK(ui_pal_ptr(255u) == ui_pal);
    memset(fa, 0x5A, NPX);
    ui_render_adj(NULL, fa);
    ui_render_adj(&v, NULL);
    CHECK_EQ(fa[0], 0x5A); CHECK_EQ(fa[NPX - 1u], 0x5A);

    TEST("H-B6 ⑧ 画面の外の add: 同じ表示値は何度描いても同じ(状態を持たない)・ui の他の画面の値に影響されない");
    CHECK_EQ(load_a(0u, &v), 0);
    memset(fa, 0xFF, NPX); render_a(&v, fa);
    ui_init(&u, 0u);
    {
        stk_view_t sv;
        clk_view_t cv;
        memset(&sv, 0, sizeof sv); memset(&cv, 0, sizeof cv);
        sv.net = STK_NET_ON; sv.have_any = 1u; sv.clock_min = 555u; sv.row[0].have = 1u; sv.row[0].price_x100 = 243300;
        cv.clock_min = 581u; cv.kind = CLK_SUN;
        ui_set_view(&u, &sv); ui_set_clk(&u, &cv);
    }
    ui_set_adj(&u, &v);
    ui_set_screen(&u, UI_SCR_ADJ, 0u);
    memset(ref, 0x00, NPX); ui_render(&u, ref);
    for (k = 0u; k < GFX_H; k++) { CHECK(memcmp(&fa[(size_t)k * GFX_STRIDE], &ref[(size_t)k * GFX_STRIDE], GFX_W) == 0); }

    TEST_REPORT("test_ui_adj");
}
