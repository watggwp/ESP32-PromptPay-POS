/**
 * @file ui_menu.cpp
 * @brief หน้าเลือกสินค้า สำหรับจอ 800x480
 *
 *  ผัง:
 *  ┌────────────────────────────────────────────────────────────┐
 *  │ แถบบน: ชื่อร้าน · สถานะการเชื่อมต่อ                          │ 58px
 *  ├──────────────────────────────────┬─────────────────────────┤
 *  │ ตารางสินค้า 3 คอลัมน์ (เลื่อนได้)  │ ตะกร้า                  │
 *  │  ┌────┐┌────┐┌────┐              │  รายการ (เลื่อนได้)      │
 *  │  │ชื่อ ││    ││    │              │  ─────────────          │
 *  │  │฿ราคา││    ││    │              │  รวม      ฿200.00       │
 *  │  └────┘└────┘└────┘              │  [ล้าง] [ชำระเงิน]      │
 *  └──────────────────────────────────┴─────────────────────────┘
 *
 *  แถวตะกร้าถูกสร้างครบทุกสินค้าตั้งแต่ต้น แล้วซ่อนแถวที่จำนวนเป็นศูนย์
 *  (LVGL flex ข้ามวัตถุที่ซ่อนอยู่ให้เอง) จึงไม่ต้องสร้าง/ลบวิดเจ็ตระหว่างใช้งาน
 */

#include "ui_menu.h"

#include <stdio.h>

#include "fonts/ui_fonts.h"
#include "pay/promptpay.h"
#include "ui_theme.h"

namespace {

/* --- ผังฝั่งซ้าย (ตารางสินค้า) --- */
constexpr lv_coord_t GRID_X    = PAD_EDGE;
constexpr lv_coord_t GRID_Y    = 74;
constexpr lv_coord_t GRID_W    = 464;
constexpr lv_coord_t GRID_H    = 386;
constexpr lv_coord_t TILE_W    = 144;
constexpr lv_coord_t TILE_H    = 118;
constexpr lv_coord_t TILE_GAP  = 16;

/* --- ผังฝั่งขวา (ตะกร้า) --- */
constexpr lv_coord_t CART_X = 500;
constexpr lv_coord_t CART_Y = 74;
constexpr lv_coord_t CART_W = 280;
constexpr lv_coord_t CART_H = 386;

struct CartRow {
    lv_obj_t *row   = nullptr;
    lv_obj_t *qty   = nullptr;
    lv_obj_t *line  = nullptr;   /**< ยอดรวมของรายการนี้ */
    lv_obj_t *unit  = nullptr;   /**< "฿65 x 2" */
};

struct Menu {
    MenuConfig     cfg{};
    MenuCheckoutCb onCheckout = nullptr;

    int qty[UI_MENU_MAX_ITEMS] = {0};

    lv_obj_t *screen     = nullptr;
    lv_obj_t *cartList   = nullptr;
    lv_obj_t *emptyHint  = nullptr;
    lv_obj_t *countLabel = nullptr;
    lv_obj_t *totalLabel = nullptr;
    lv_obj_t *payBtn     = nullptr;
    lv_obj_t *clearBtn   = nullptr;
    lv_obj_t *linkIcon   = nullptr;
    lv_obj_t *linkText   = nullptr;

    lv_obj_t *badge[UI_MENU_MAX_ITEMS] = {nullptr};   /**< ป้ายจำนวนบนการ์ดสินค้า */
    CartRow   cart[UI_MENU_MAX_ITEMS];

    /** เลขที่บิลถัดไป - เดินหน้าทุกครั้งที่กดชำระเงิน */
    uint32_t nextOrderNo = 1001;
    char     orderNo[24] = {0};
};

Menu m;

/* ========================================================================== */
/*  ตัวช่วยสร้างวิดเจ็ต (ชุดเดียวกับ ui_payment.cpp)                            */
/* ========================================================================== */

lv_obj_t *makeBox(lv_obj_t *parent, lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_set_size(o, w, h);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    lv_obj_set_style_radius(o, 0, 0);
    return o;
}

lv_obj_t *makeLabel(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    return l;
}

lv_obj_t *makeButton(lv_obj_t *parent, const char *text, lv_coord_t w, lv_coord_t h, bool primary)
{
    lv_obj_t *b = lv_btn_create(parent);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, R_BTN, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_border_width(b, primary ? 0 : 1, 0);

    if (primary) {
        lv_obj_set_style_bg_color(b, COL_ACCENT, 0);
        lv_obj_set_style_bg_grad_color(b, COL_ACCENT_2, 0);
        lv_obj_set_style_bg_grad_dir(b, LV_GRAD_DIR_HOR, 0);
        lv_obj_set_style_shadow_width(b, 12, 0);
        lv_obj_set_style_shadow_ofs_y(b, 6, 0);
        lv_obj_set_style_shadow_color(b, COL_ACCENT, 0);
        lv_obj_set_style_shadow_opa(b, 90, 0);
        lv_obj_set_style_bg_color(b, lv_color_darken(COL_ACCENT, 40), LV_STATE_PRESSED);
        lv_obj_set_style_bg_grad_color(b, lv_color_darken(COL_ACCENT_2, 40), LV_STATE_PRESSED);
        /* ปุ่มจางลงเมื่อกดไม่ได้ เพื่อให้เห็นว่าตะกร้ายังว่าง */
        lv_obj_set_style_bg_color(b, COL_SURFACE_2, LV_STATE_DISABLED);
        lv_obj_set_style_bg_grad_color(b, COL_SURFACE_2, LV_STATE_DISABLED);
        lv_obj_set_style_shadow_opa(b, 0, LV_STATE_DISABLED);
    } else {
        lv_obj_set_style_bg_color(b, COL_SURFACE_2, 0);
        lv_obj_set_style_border_color(b, COL_STROKE, 0);
        lv_obj_set_style_bg_color(b, lv_color_lighten(COL_SURFACE_2, 30), LV_STATE_PRESSED);
    }

    lv_obj_t *l = makeLabel(b, text, &font_th_26, primary ? COL_WHITE : COL_TXT_HI);
    lv_obj_set_style_text_color(l, COL_TXT_LO, LV_STATE_DISABLED);
    lv_obj_center(l);
    return b;
}

/* ========================================================================== */
/*  ตะกร้า                                                                     */
/* ========================================================================== */

int32_t itemSatang(int i)
{
    return promptpay::toSatang(m.cfg.items[i].price);
}

int32_t cartTotalSatang()
{
    int32_t total = 0;
    for (int i = 0; i < m.cfg.count; ++i) {
        total += itemSatang(i) * m.qty[i];
    }
    return total;
}

int cartItemCount()
{
    int n = 0;
    for (int i = 0; i < m.cfg.count; ++i) {
        n += m.qty[i];
    }
    return n;
}

/** วาดตะกร้าใหม่ทั้งหมดจาก m.qty */
void refreshCart()
{
    char buf[64];

    for (int i = 0; i < m.cfg.count; ++i) {
        const bool inCart = (m.qty[i] > 0);

        /* ป้ายจำนวนบนการ์ดสินค้า */
        if (inCart) {
            lv_obj_clear_flag(m.badge[i], LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text_fmt(lv_obj_get_child(m.badge[i], 0), "%d", m.qty[i]);
        } else {
            lv_obj_add_flag(m.badge[i], LV_OBJ_FLAG_HIDDEN);
        }

        /* แถวในตะกร้า */
        if (!inCart) {
            lv_obj_add_flag(m.cart[i].row, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_clear_flag(m.cart[i].row, LV_OBJ_FLAG_HIDDEN);

        lv_label_set_text_fmt(m.cart[i].qty, "%d", m.qty[i]);

        snprintf(buf, sizeof(buf), "฿%s",
                 promptpay::formatSatang(itemSatang(i) * m.qty[i]).c_str());
        lv_label_set_text(m.cart[i].line, buf);

        snprintf(buf, sizeof(buf), "฿%s x %d",
                 promptpay::formatSatang(itemSatang(i)).c_str(), m.qty[i]);
        lv_label_set_text(m.cart[i].unit, buf);
    }

    const int     count = cartItemCount();
    const int32_t total = cartTotalSatang();

    lv_label_set_text(m.totalLabel, promptpay::formatSatang(total).c_str());

    if (count > 0) {
        lv_label_set_text_fmt(m.countLabel, "%d ชิ้น", count);
        lv_obj_add_flag(m.emptyHint, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_state(m.payBtn, LV_STATE_DISABLED);
        lv_obj_clear_state(m.clearBtn, LV_STATE_DISABLED);
    } else {
        lv_label_set_text(m.countLabel, "ว่าง");
        lv_obj_clear_flag(m.emptyHint, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_state(m.payBtn, LV_STATE_DISABLED);
        lv_obj_add_state(m.clearBtn, LV_STATE_DISABLED);
    }
}

void clearCart()
{
    for (int i = 0; i < m.cfg.count; ++i) {
        m.qty[i] = 0;
    }
    refreshCart();
}

/* ========================================================================== */
/*  เหตุการณ์                                                                  */
/* ========================================================================== */

/** ดัชนีสินค้าเก็บไว้ใน user_data ของวิดเจ็ต */
int indexOf(lv_event_t *e)
{
    return static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
}

void onTileClicked(lv_event_t *e)
{
    const int i = indexOf(e);
    if (m.qty[i] < 99) {
        m.qty[i]++;
        refreshCart();
    }
}

void onPlusClicked(lv_event_t *e)
{
    const int i = indexOf(e);
    if (m.qty[i] < 99) {
        m.qty[i]++;
        refreshCart();
    }
}

void onMinusClicked(lv_event_t *e)
{
    const int i = indexOf(e);
    if (m.qty[i] > 0) {
        m.qty[i]--;
        refreshCart();
    }
}

void onClearClicked(lv_event_t *)
{
    clearCart();
}

void onPayClicked(lv_event_t *)
{
    if (cartItemCount() == 0 || m.onCheckout == nullptr) {
        return;
    }

    snprintf(m.orderNo, sizeof(m.orderNo), "#%lu",
             static_cast<unsigned long>(m.nextOrderNo++));

    PaymentOrder order{};
    order.orderNo     = m.orderNo;
    order.itemCount   = cartItemCount();
    order.subtotal    = cartTotalSatang() / 100.0;
    order.discount    = 0.0;
    order.vatRate     = m.cfg.vatRate;
    order.vatIncluded = m.cfg.vatIncluded;

    m.onCheckout(order);
}

/* ========================================================================== */
/*  สร้างหน้าจอ                                                                */
/* ========================================================================== */

void buildTopBar(lv_obj_t *parent)
{
    lv_obj_t *bar = makeBox(parent, SCR_W, TOPBAR_H);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(bar, COL_TOPBAR, 0);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(bar, COL_STROKE, 0);

    lv_obj_t *name = makeLabel(bar, m.cfg.merchantName, &font_th_26, COL_TXT_HI);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, PAD_EDGE, 0);

    lv_obj_t *chip = makeBox(bar, LV_SIZE_CONTENT, 30);
    lv_obj_align(chip, LV_ALIGN_RIGHT_MID, -PAD_EDGE, 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(chip, COL_SURFACE_2, 0);
    lv_obj_set_style_radius(chip, R_PILL, 0);
    lv_obj_set_style_pad_hor(chip, 14, 0);
    lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(chip, 8, 0);

    m.linkIcon = makeLabel(chip, LV_SYMBOL_WIFI, &font_th_16, COL_DANGER);
    lv_obj_set_style_pad_top(m.linkIcon, 2, 0);
    m.linkText = makeLabel(chip, "กำลังเชื่อมต่อ...", &font_th_16, COL_TXT_MID);
}

/** การ์ดสินค้าหนึ่งใบ */
void buildTile(lv_obj_t *parent, int i)
{
    lv_obj_t *tile = makeBox(parent, TILE_W, TILE_H);
    lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(tile, COL_SURFACE, 0);
    lv_obj_set_style_bg_color(tile, COL_SURFACE_2, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(tile, 1, 0);
    lv_obj_set_style_border_color(tile, COL_STROKE, 0);
    lv_obj_set_style_border_color(tile, COL_ACCENT, LV_STATE_PRESSED);
    lv_obj_set_style_radius(tile, R_PANEL, 0);
    lv_obj_set_style_pad_all(tile, 12, 0);
    lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(tile, onTileClicked, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(i)));

    /* ชื่อสินค้า ตัดได้สองบรรทัด */
    lv_obj_t *name = makeLabel(tile, m.cfg.items[i].name, &font_th_20, COL_TXT_HI);
    lv_obj_set_width(name, TILE_W - 24);
    lv_label_set_long_mode(name, LV_LABEL_LONG_WRAP);
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, 0, 0);

    char buf[32];
    snprintf(buf, sizeof(buf), "฿%s", promptpay::formatSatang(itemSatang(i)).c_str());
    lv_obj_t *price = makeLabel(tile, buf, &font_th_26, COL_ACCENT_2);
    lv_obj_align(price, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    /* ป้ายจำนวน มุมขวาบน ซ่อนไว้จนกว่าจะมีในตะกร้า */
    m.badge[i] = makeBox(tile, 28, 28);
    lv_obj_align(m.badge[i], LV_ALIGN_TOP_RIGHT, 0, -2);
    lv_obj_set_style_radius(m.badge[i], LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(m.badge[i], LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(m.badge[i], COL_ACCENT, 0);
    lv_obj_add_flag(m.badge[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *badgeText = makeLabel(m.badge[i], "0", &font_th_20, COL_WHITE);
    lv_obj_center(badgeText);
}

void buildGrid(lv_obj_t *parent)
{
    lv_obj_t *grid = lv_obj_create(parent);
    lv_obj_set_pos(grid, GRID_X, GRID_Y);
    lv_obj_set_size(grid, GRID_W, GRID_H);
    lv_obj_set_style_bg_opa(grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(grid, 0, 0);
    lv_obj_set_style_pad_all(grid, 0, 0);
    lv_obj_set_style_pad_row(grid, TILE_GAP, 0);
    lv_obj_set_style_pad_column(grid, TILE_GAP, 0);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    /* มีสินค้าเกินสามแถวก็เลื่อนดูได้ */
    lv_obj_set_scroll_dir(grid, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_AUTO);

    for (int i = 0; i < m.cfg.count; ++i) {
        buildTile(grid, i);
    }
}

/** แถวหนึ่งในตะกร้า: บรรทัดบนชื่อ+ยอดรวม บรรทัดล่างปุ่มเพิ่มลด */
void buildCartRow(lv_obj_t *parent, int i)
{
    CartRow &c = m.cart[i];

    c.row = makeBox(parent, LV_PCT(100), 54);
    lv_obj_add_flag(c.row, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *name = makeLabel(c.row, m.cfg.items[i].name, &font_th_20, COL_TXT_HI);
    lv_obj_set_width(name, 150);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, 0, 0);

    c.line = makeLabel(c.row, "", &font_th_20, COL_TXT_HI);
    lv_obj_align(c.line, LV_ALIGN_TOP_RIGHT, 0, 0);

    lv_obj_t *minus = lv_btn_create(c.row);
    lv_obj_set_size(minus, 30, 26);
    lv_obj_align(minus, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_set_style_radius(minus, 8, 0);
    lv_obj_set_style_bg_color(minus, COL_SURFACE_2, 0);
    lv_obj_set_style_bg_color(minus, COL_STROKE, LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(minus, 0, 0);
    lv_obj_add_event_cb(minus, onMinusClicked, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(i)));
    lv_obj_t *minusLbl = makeLabel(minus, "-", &font_th_26, COL_TXT_HI);
    lv_obj_center(minusLbl);

    c.qty = makeLabel(c.row, "0", &font_th_20, COL_TXT_HI);
    lv_obj_set_width(c.qty, 28);
    lv_obj_set_style_text_align(c.qty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(c.qty, LV_ALIGN_BOTTOM_LEFT, 34, -2);

    lv_obj_t *plus = lv_btn_create(c.row);
    lv_obj_set_size(plus, 30, 26);
    lv_obj_align(plus, LV_ALIGN_BOTTOM_LEFT, 66, 0);
    lv_obj_set_style_radius(plus, 8, 0);
    lv_obj_set_style_bg_color(plus, COL_SURFACE_2, 0);
    lv_obj_set_style_bg_color(plus, COL_STROKE, LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(plus, 0, 0);
    lv_obj_add_event_cb(plus, onPlusClicked, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(i)));
    lv_obj_t *plusLbl = makeLabel(plus, "+", &font_th_26, COL_TXT_HI);
    lv_obj_center(plusLbl);

    c.unit = makeLabel(c.row, "", &font_th_16, COL_TXT_LO);
    lv_obj_align(c.unit, LV_ALIGN_BOTTOM_RIGHT, 0, -4);
}

void buildCart(lv_obj_t *parent)
{
    lv_obj_t *panel = makeBox(parent, CART_W, CART_H);
    lv_obj_set_pos(panel, CART_X, CART_Y);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(panel, COL_SURFACE, 0);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_border_color(panel, COL_STROKE, 0);
    lv_obj_set_style_radius(panel, R_CARD, 0);
    lv_obj_set_style_pad_all(panel, 16, 0);

    /* --- หัวตะกร้า --- */
    lv_obj_t *title = makeLabel(panel, "ตะกร้า", &font_th_26, COL_TXT_HI);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    m.countLabel = makeLabel(panel, "ว่าง", &font_th_20, COL_TXT_LO);
    lv_obj_align(m.countLabel, LV_ALIGN_TOP_RIGHT, 0, 4);

    /* --- รายการ --- */
    m.cartList = lv_obj_create(panel);
    lv_obj_set_size(m.cartList, CART_W - 32, 210);
    lv_obj_align(m.cartList, LV_ALIGN_TOP_LEFT, 0, 38);
    lv_obj_set_style_bg_opa(m.cartList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(m.cartList, 0, 0);
    lv_obj_set_style_pad_all(m.cartList, 0, 0);
    lv_obj_set_style_pad_row(m.cartList, 6, 0);
    lv_obj_set_flex_flow(m.cartList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(m.cartList, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(m.cartList, LV_SCROLLBAR_MODE_AUTO);

    for (int i = 0; i < m.cfg.count; ++i) {
        buildCartRow(m.cartList, i);
    }

    m.emptyHint = makeLabel(panel, "แตะสินค้าทางซ้าย\nเพื่อเพิ่มลงตะกร้า", &font_th_20, COL_TXT_LO);
    lv_obj_set_style_text_align(m.emptyHint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(m.emptyHint, LV_ALIGN_TOP_MID, 0, 108);

    /* --- เส้นคั่น + ยอดรวม --- */
    lv_obj_t *divider = makeBox(panel, CART_W - 32, 1);
    lv_obj_align(divider, LV_ALIGN_TOP_LEFT, 0, 256);
    lv_obj_set_style_bg_opa(divider, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(divider, COL_STROKE, 0);

    lv_obj_t *totalCaption = makeLabel(panel, "รวมทั้งสิ้น", &font_th_20, COL_TXT_MID);
    lv_obj_align(totalCaption, LV_ALIGN_TOP_LEFT, 0, 274);

    lv_obj_t *baht = makeLabel(panel, "฿", &font_th_20, COL_ACCENT_2);
    lv_obj_align(baht, LV_ALIGN_TOP_RIGHT, -0, 274);

    m.totalLabel = makeLabel(panel, "0.00", &font_th_34, COL_TXT_HI);
    lv_obj_align(m.totalLabel, LV_ALIGN_TOP_RIGHT, 0, 264);
    lv_obj_align_to(baht, m.totalLabel, LV_ALIGN_OUT_LEFT_BOTTOM, -6, -8);

    /* --- ปุ่ม --- */
    m.clearBtn = makeButton(panel, "ล้าง", 76, 50, false);
    lv_obj_align(m.clearBtn, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_obj_add_event_cb(m.clearBtn, onClearClicked, LV_EVENT_CLICKED, nullptr);

    m.payBtn = makeButton(panel, "ชำระเงิน", 160, 50, true);
    lv_obj_align(m.payBtn, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(m.payBtn, onPayClicked, LV_EVENT_CLICKED, nullptr);
}

}  // namespace

/* ========================================================================== */
/*  API สาธารณะ                                                                */
/* ========================================================================== */

void ui_menu_create(const MenuConfig &config, MenuCheckoutCb onCheckout)
{
    m.cfg        = config;
    m.onCheckout = onCheckout;

    if (m.cfg.count > UI_MENU_MAX_ITEMS) {
        LV_LOG_WARN("สินค้ามี %d รายการ เกิน UI_MENU_MAX_ITEMS (%d) ส่วนเกินจะไม่แสดง",
                    m.cfg.count, UI_MENU_MAX_ITEMS);
        m.cfg.count = UI_MENU_MAX_ITEMS;
    }

    m.screen = lv_obj_create(nullptr);
    lv_obj_clear_flag(m.screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(m.screen, COL_BG, 0);
    lv_obj_set_style_bg_grad_color(m.screen, COL_BG_GRAD, 0);
    lv_obj_set_style_bg_grad_dir(m.screen, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_pad_all(m.screen, 0, 0);

    buildTopBar(m.screen);
    buildGrid(m.screen);
    buildCart(m.screen);

    refreshCart();
    lv_scr_load(m.screen);
}

void ui_menu_show()
{
    clearCart();
    /* เลื่อนรายการกลับขึ้นบนสุด ไม่งั้นบิลใหม่จะเริ่มที่ตำแหน่งที่บิลก่อนเลื่อนค้างไว้ */
    lv_obj_scroll_to_y(m.cartList, 0, LV_ANIM_OFF);
    lv_scr_load_anim(m.screen, LV_SCR_LOAD_ANIM_MOVE_RIGHT, 220, 0, false);
}

void ui_menu_set_link(bool wifi, bool broker, bool readerOnline)
{
    if (m.linkIcon == nullptr) {
        return;
    }

    const char *text;
    lv_color_t  color;

    if (!wifi) {
        text  = "ไม่มีเน็ต";
        color = COL_DANGER;
    } else if (!broker) {
        text  = "ต่อเซิร์ฟเวอร์ไม่ได้";
        color = COL_DANGER;
    } else if (!readerOnline) {
        text  = "ตัวอ่านเมลออฟไลน์";
        color = COL_WARN;
    } else {
        text  = "พร้อมรับเงิน";
        color = COL_SUCCESS;
    }

    lv_obj_set_style_text_color(m.linkIcon, color, 0);
    lv_label_set_text(m.linkText, text);
}
