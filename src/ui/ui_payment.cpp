/**
 * @file ui_payment.cpp
 * @brief หน้าจอชำระเงิน QR พร้อมเพย์ สำหรับจอ 800x480
 *
 *  ผัง:
 *  ┌────────────────────────────────────────────────────────────┐
 *  │ แถบบน: ปุ่มย้อนกลับ · ชื่อร้าน · สถานะการเชื่อมต่อ           │ 58px
 *  ├──────────────────────┬─────────────────────────────────────┤
 *  │ การ์ด QR (ขาว)        │ ยอดที่ต้องชำระ (ตัวเลขใหญ่)          │
 *  │  · แถบหัว "พร้อมเพย์" │ การ์ดรายละเอียดออเดอร์               │
 *  │  · QR + กรอบมุม       │ วงแหวนนับถอยหลัง + ชิปสถานะ          │
 *  │  · ชื่อบัญชี          │ ปุ่ม [   ยกเลิกรายการ   ]            │
 *  └──────────────────────┴─────────────────────────────────────┘
 *
 *  การยกเลิกต้องยืนยันในกล่องซ้อนก่อน เพราะถ้ากดพลาดตอนลูกค้ากำลังโอน
 *  เงินจะเข้าบัญชีจริงแต่ตู้ไม่ได้รออยู่แล้ว กลายเป็นยอดค้างที่ต้องตามคืน
 *
 *  วิดเจ็ตทั้งหมดสร้างครั้งเดียวใน ui_payment_init() แล้วใช้ซ้ำทุกบิล
 *  ui_payment_start() แค่เปลี่ยนค่าในวิดเจ็ตเดิม จึงสลับหน้าได้ทันที
 */

#include "ui_payment.h"

#include <esp_random.h>
#include <stdio.h>
#include <string.h>
#include <string>

#include "fonts/ui_fonts.h"
#include "ui_theme.h"

namespace {

/** สถานะของหน้าจอ */
enum class State {
    Idle,      /**< ไม่ได้แสดงอยู่ - ไม่รับเงินเข้า */
    Waiting,   /**< รอลูกค้าสแกนจ่าย */
    Expired,   /**< QR หมดอายุ */
    Paid,      /**< ได้รับเงินแล้ว */
};

/** แถวหนึ่งในการ์ดรายละเอียด เก็บไว้เพื่ออัปเดต/ซ่อนทีหลัง */
struct Row {
    lv_obj_t *row   = nullptr;
    lv_obj_t *label = nullptr;
    lv_obj_t *value = nullptr;
};

struct Ui {
    TerminalConfig cfg{};
    PaymentOrder   order{};
    PaymentExitCb  onExit = nullptr;

    State    state     = State::Idle;
    uint32_t remaining = 0;   /**< วินาทีที่เหลือ */

    /** เลขที่ออเดอร์ - คัดลอกเก็บเอง ผู้เรียกจึงไม่ต้องรักษาบัฟเฟอร์ไว้ */
    char orderNo[24] = {0};

    /**
     * ยอดที่รออยู่จริง หน่วยสตางค์ = ยอดฐาน + เศษสตางค์อ้างอิงที่สุ่มมา
     * ยอดนี้คือตัวระบุออเดอร์ เพราะเมลแจ้งเงินเข้าไม่มีเลขออเดอร์มาด้วย
     */
    int32_t chargeSatang = 0;

    lv_obj_t   *screen     = nullptr;
    lv_timer_t *countdown  = nullptr;
    lv_timer_t *toastTimer = nullptr;
    lv_timer_t *autoBack   = nullptr;

    /* วิดเจ็ตที่ต้องอัปเดตระหว่างทาง */
    lv_obj_t *qr          = nullptr;
    lv_obj_t *qrVeil      = nullptr;   /**< ฝ้าคลุม QR ตอนหมดอายุ */
    lv_obj_t *orderLabel  = nullptr;
    lv_obj_t *amountLabel = nullptr;
    lv_obj_t *arc         = nullptr;
    lv_obj_t *timeLabel   = nullptr;
    lv_obj_t *timeCaption = nullptr;
    lv_obj_t *statusDot   = nullptr;
    lv_obj_t *statusText  = nullptr;
    lv_obj_t *cancelLbl   = nullptr;   /**< ข้อความบนปุ่มเดียวด้านล่าง */

    /* กล่องยืนยันก่อนยกเลิกรายการ */
    lv_obj_t *confirm = nullptr;

    Row rowSubtotal, rowDiscount, rowVat, rowSatang;

    /* ชิปสถานะการเชื่อมต่อบนแถบบน */
    lv_obj_t *linkIcon = nullptr;
    lv_obj_t *linkText = nullptr;

    /* หน้าจอ "ชำระสำเร็จ" */
    lv_obj_t *overlay     = nullptr;
    lv_obj_t *overlayCard = nullptr;
    lv_obj_t *overlayAmt  = nullptr;
    lv_obj_t *overlayRef  = nullptr;

    /* แถบเตือนตอนได้รับเงินที่ไม่ตรงกับรายการนี้ */
    lv_obj_t *toast     = nullptr;
    lv_obj_t *toastText = nullptr;
};

Ui g;

/**
 * สุ่มเศษสตางค์อ้างอิงในช่วงที่ตั้งไว้
 *
 * ตู้เดียวออกออเดอร์ทีละใบ จึงไม่ต้องจองช่องเหมือน reserveSatang() ใน server.js
 * แต่ถ้ามีหลายตู้ใช้บัญชีพร้อมเพย์เดียวกัน ต้องแบ่งช่วง SATANG ให้ไม่ทับกัน
 * ไม่งั้นสองตู้อาจรอยอดเดียวกันแล้วนับเงินก้อนเดียวเป็นของทั้งคู่
 */
int32_t pickSatang()
{
    const int32_t lo = g.cfg.satangMin;
    const int32_t hi = g.cfg.satangMax;
    if (hi <= lo) {
        return lo;
    }
    return lo + static_cast<int32_t>(esp_random() % static_cast<uint32_t>(hi - lo + 1));
}

/* ========================================================================== */
/*  ตัวช่วยสร้างวิดเจ็ต                                                        */
/* ========================================================================== */

/** ล้างสไตล์เริ่มต้นของ lv_obj_create ให้เป็นกล่องเปล่า ๆ ไม่มีขอบไม่มีพื้น */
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

/** การ์ดพื้นเข้มมีขอบบาง ๆ */
lv_obj_t *makeCard(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, lv_coord_t radius)
{
    lv_obj_t *c = makeBox(parent, w, h);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, COL_SURFACE, 0);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_border_color(c, COL_STROKE, 0);
    lv_obj_set_style_radius(c, radius, 0);
    return c;
}

lv_obj_t *makeLabel(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    return l;
}

/**
 * @note เคยมี makeGlow() ทำวงเรืองแสงด้วยเงาฟุ้งกว้าง 200-260px ตรงนี้
 *       ถอดออกแล้วเพราะ LVGL v8 เบลอเงาด้วยซอฟต์แวร์ ต้นทุนโตตามความกว้างเงา
 *       และเมื่อวาดแบบแบ่งแถบ เงาหนึ่งวงจะถูกคำนวณใหม่ทุกแถบที่มันพาดผ่าน
 *       (เงากว้าง 260px พาดผ่าน 13 แถบ = เบลอใหม่ 13 รอบ) ทำให้จอค่อย ๆ
 *       ไล่ลงมาเป็นวินาที ถ้าจะใส่เงา ให้คุมให้ shadow_width + radius
 *       ไม่เกิน LV_SHADOW_CACHE_SIZE ใน lv_conf.h จะได้ถูกแคชไว้ใช้ซ้ำ
 */

/** แถวรายละเอียด: ป้ายชิดซ้าย ค่าชิดขวา */
Row makeDetailRow(lv_obj_t *parent, lv_color_t valueColor)
{
    Row r;
    r.row = makeBox(parent, LV_PCT(100), 30);
    lv_obj_set_flex_flow(r.row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r.row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    r.label = makeLabel(r.row, "", &font_th_20, COL_TXT_MID);
    lv_obj_set_flex_grow(r.label, 1);

    r.value = makeLabel(r.row, "", &font_th_20, valueColor);
    return r;
}

/** ปุ่มสี่เหลี่ยมมนพร้อมข้อความไทย */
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
        /* เงาสีเดียวกับปุ่มทำให้ดูลอยขึ้นมาจากพื้นหลัง (คุมให้เล็กพอเข้าแคชเงา) */
        lv_obj_set_style_shadow_width(b, 12, 0);
        lv_obj_set_style_shadow_ofs_y(b, 6, 0);
        lv_obj_set_style_shadow_color(b, COL_ACCENT, 0);
        lv_obj_set_style_shadow_opa(b, 90, 0);
        lv_obj_set_style_bg_color(b, lv_color_darken(COL_ACCENT, 40), LV_STATE_PRESSED);
        lv_obj_set_style_bg_grad_color(b, lv_color_darken(COL_ACCENT_2, 40), LV_STATE_PRESSED);
    } else {
        lv_obj_set_style_bg_color(b, COL_SURFACE_2, 0);
        lv_obj_set_style_border_color(b, COL_STROKE, 0);
        lv_obj_set_style_bg_color(b, lv_color_lighten(COL_SURFACE_2, 30), LV_STATE_PRESSED);
    }

    lv_obj_t *l = makeLabel(b, text, &font_th_26, primary ? COL_WHITE : COL_TXT_HI);
    lv_obj_center(l);
    return b;
}

/** เปลี่ยนปุ่มที่สร้างแล้วให้เป็นสีแดง สำหรับการกระทำที่ย้อนกลับไม่ได้ */
void styleAsDanger(lv_obj_t *btn)
{
    lv_obj_set_style_bg_color(btn, COL_DANGER, 0);
    lv_obj_set_style_bg_grad_dir(btn, LV_GRAD_DIR_NONE, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_bg_color(btn, lv_color_darken(COL_DANGER, 40), LV_STATE_PRESSED);
    lv_obj_t *l = lv_obj_get_child(btn, 0);
    if (l != nullptr) {
        lv_obj_set_style_text_color(l, COL_WHITE, 0);
    }
}

/* ========================================================================== */
/*  แอนิเมชัน                                                                  */
/* ========================================================================== */

void animBgOpaCb(void *obj, int32_t v)
{
    lv_obj_set_style_bg_opa(static_cast<lv_obj_t *>(obj), static_cast<lv_opa_t>(v), 0);
}

void animBorderOpaCb(void *obj, int32_t v)
{
    lv_obj_set_style_border_opa(static_cast<lv_obj_t *>(obj), static_cast<lv_opa_t>(v), 0);
}

void animOpaCb(void *obj, int32_t v)
{
    lv_obj_set_style_opa(static_cast<lv_obj_t *>(obj), static_cast<lv_opa_t>(v), 0);
}

void animYCb(void *obj, int32_t v)
{
    lv_obj_set_y(static_cast<lv_obj_t *>(obj), v);
}

/** ทำให้วัตถุกะพริบเป็นจังหวะไปเรื่อย ๆ */
void startPulse(lv_obj_t *obj, lv_anim_exec_xcb_t cb, int32_t from, int32_t to, uint32_t period)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, cb);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_time(&a, period);
    lv_anim_set_playback_time(&a, period);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_start(&a);
}

/* ========================================================================== */
/*  ออกจากหน้าชำระเงิน                                                         */
/* ========================================================================== */

void leaveScreen(bool paid)
{
    g.state = State::Idle;
    if (g.countdown != nullptr) {
        lv_timer_pause(g.countdown);
    }
    if (g.autoBack != nullptr) {
        lv_timer_del(g.autoBack);
        g.autoBack = nullptr;
    }
    if (g.overlay != nullptr) {
        lv_obj_add_flag(g.overlay, LV_OBJ_FLAG_HIDDEN);
    }
    if (g.confirm != nullptr) {
        lv_obj_add_flag(g.confirm, LV_OBJ_FLAG_HIDDEN);
    }
    if (g.toast != nullptr) {
        lv_obj_add_flag(g.toast, LV_OBJ_FLAG_HIDDEN);
    }
    if (g.onExit != nullptr) {
        g.onExit(paid);
    }
}

void showConfirm();

/**
 * ขอออกจากหน้าชำระเงิน
 *
 * ถามยืนยันเฉพาะตอนที่ QR ยังใช้ได้อยู่ เพราะนั่นคือจังหวะเดียวที่การกดพลาด
 * มีราคา - ลูกค้าอาจกำลังโอนอยู่พอดี ส่วนตอนหมดอายุหรือจ่ายเสร็จแล้วไม่มีอะไรให้เสีย
 */
void requestExit()
{
    if (g.state == State::Waiting) {
        showConfirm();
    } else {
        leaveScreen(g.state == State::Paid);
    }
}

void onBackClicked(lv_event_t *)
{
    requestExit();
}

/* ========================================================================== */
/*  แถบบนสุด                                                                   */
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

    /* ปุ่มย้อนกลับทรงกลม */
    lv_obj_t *back = lv_btn_create(bar);
    lv_obj_set_size(back, 40, 40);
    lv_obj_align(back, LV_ALIGN_LEFT_MID, PAD_EDGE, 0);
    lv_obj_set_style_radius(back, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(back, COL_SURFACE_2, 0);
    lv_obj_set_style_bg_color(back, COL_STROKE, LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(back, 0, 0);
    lv_obj_add_event_cb(back, onBackClicked, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *backIcon = makeLabel(back, LV_SYMBOL_LEFT, &font_th_20, COL_TXT_HI);
    lv_obj_center(backIcon);

    lv_obj_t *name = makeLabel(bar, g.cfg.merchantName, &font_th_26, COL_TXT_HI);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, PAD_EDGE + 40 + 14, 0);

    /* ชิปสถานะการเชื่อมต่อ มุมขวา */
    lv_obj_t *chip = makeBox(bar, LV_SIZE_CONTENT, 30);
    lv_obj_align(chip, LV_ALIGN_RIGHT_MID, -PAD_EDGE, 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(chip, COL_SURFACE_2, 0);
    lv_obj_set_style_radius(chip, R_PILL, 0);
    lv_obj_set_style_pad_hor(chip, 14, 0);
    lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(chip, 8, 0);

    g.linkIcon = makeLabel(chip, LV_SYMBOL_WIFI, &font_th_16, COL_DANGER);
    lv_obj_set_style_pad_top(g.linkIcon, 2, 0);
    g.linkText = makeLabel(chip, "กำลังเชื่อมต่อ...", &font_th_16, COL_TXT_MID);
}

/* ========================================================================== */
/*  การ์ด QR ฝั่งซ้าย                                                          */
/* ========================================================================== */

/** กรอบมุมรอบ QR แบบช่องมองกล้อง - สี่ชิ้น ชิ้นละมุม */
void buildQrBrackets(lv_obj_t *parent, lv_obj_t *qr)
{
    struct Corner {
        lv_align_t       align;
        lv_border_side_t side;
        lv_coord_t       dx, dy;
    };
    static const Corner corners[] = {
        {LV_ALIGN_TOP_LEFT,     static_cast<lv_border_side_t>(LV_BORDER_SIDE_LEFT  | LV_BORDER_SIDE_TOP),    -12, -12},
        {LV_ALIGN_TOP_RIGHT,    static_cast<lv_border_side_t>(LV_BORDER_SIDE_RIGHT | LV_BORDER_SIDE_TOP),     12, -12},
        {LV_ALIGN_BOTTOM_LEFT,  static_cast<lv_border_side_t>(LV_BORDER_SIDE_LEFT  | LV_BORDER_SIDE_BOTTOM), -12,  12},
        {LV_ALIGN_BOTTOM_RIGHT, static_cast<lv_border_side_t>(LV_BORDER_SIDE_RIGHT | LV_BORDER_SIDE_BOTTOM),  12,  12},
    };

    for (const Corner &c : corners) {
        lv_obj_t *b = makeBox(parent, 30, 30);
        lv_obj_set_style_border_width(b, 4, 0);
        lv_obj_set_style_border_color(b, COL_ACCENT, 0);
        lv_obj_set_style_border_side(b, c.side, 0);
        lv_obj_set_style_radius(b, 10, 0);
        lv_obj_align_to(b, qr, c.align, c.dx, c.dy);
        /* กะพริบพร้อมกันทั้งสี่มุม สื่อว่ากำลังรอสแกน */
        startPulse(b, animBorderOpaCb, 255, 70, 900);
    }
}

void buildQrCard(lv_obj_t *parent)
{
    lv_obj_t *card = makeBox(parent, QRCARD_W, QRCARD_H);
    lv_obj_set_pos(card, QRCARD_X, QRCARD_Y);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(card, COL_WHITE, 0);
    lv_obj_set_style_radius(card, R_CARD, 0);
    lv_obj_set_style_shadow_width(card, 16, 0);
    lv_obj_set_style_shadow_ofs_y(card, 6, 0);
    lv_obj_set_style_shadow_color(card, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_opa(card, 110, 0);
    /* ตัดมุมลูกให้โค้งตามการ์ด เพื่อให้แถบหัวสีน้ำเงินโค้งมุมบนด้วย */
    lv_obj_set_style_clip_corner(card, true, 0);

    /* --- แถบหัว "พร้อมเพย์" --- */
    lv_obj_t *band = makeBox(card, QRCARD_W, 62);
    lv_obj_set_pos(band, 0, 0);
    lv_obj_set_style_bg_opa(band, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(band, COL_ACCENT, 0);
    lv_obj_set_style_bg_grad_color(band, COL_ACCENT_2, 0);
    lv_obj_set_style_bg_grad_dir(band, LV_GRAD_DIR_HOR, 0);
    lv_obj_t *bandText = makeLabel(band, "พร้อมเพย์", &font_th_26, COL_WHITE);
    lv_obj_center(bandText);

    /* --- QR (เนื้อหาใส่ทีหลังใน refreshQr) --- */
    g.qr = lv_qrcode_create(card, 212, COL_ON_CARD, COL_WHITE);
    lv_obj_align(g.qr, LV_ALIGN_TOP_MID, 0, 88);

    buildQrBrackets(card, g.qr);

    /* ฝ้าคลุม QR ตอนหมดอายุ (ซ่อนไว้ก่อน) */
    g.qrVeil = makeBox(card, 212, 212);
    lv_obj_align(g.qrVeil, LV_ALIGN_TOP_MID, 0, 88);
    lv_obj_set_style_bg_color(g.qrVeil, COL_WHITE, 0);
    lv_obj_set_style_bg_opa(g.qrVeil, 220, 0);
    lv_obj_add_flag(g.qrVeil, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *veilText = makeLabel(g.qrVeil, "QR หมดอายุ", &font_th_26, COL_DANGER);
    lv_obj_center(veilText);

    /* --- คำอธิบายใต้ QR --- */
    lv_obj_t *hint = makeLabel(card, "สแกนด้วยแอปธนาคารของคุณ", &font_th_20, COL_ON_CARD);
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 318);

    lv_obj_t *acct = makeLabel(card, g.cfg.merchantLegal, &font_th_16, COL_ON_CARD_MID);
    lv_obj_align(acct, LV_ALIGN_TOP_MID, 0, 348);
}

/* ========================================================================== */
/*  คอลัมน์ขวา                                                                 */
/* ========================================================================== */

void buildAmountBlock(lv_obj_t *parent)
{
    lv_obj_t *caption = makeLabel(parent, "ยอดที่ต้องชำระ", &font_th_20, COL_TXT_MID);
    lv_obj_set_pos(caption, RIGHT_X, 78);

    /* RIGHT_X + RIGHT_W = SCR_W - PAD_EDGE พอดี จึงชิดขวาได้ตรงกับคอลัมน์ */
    g.orderLabel = makeLabel(parent, "", &font_th_20, COL_TXT_LO);
    lv_obj_align(g.orderLabel, LV_ALIGN_TOP_RIGHT, -PAD_EDGE, 78);

    lv_obj_t *row = makeBox(parent, RIGHT_W, 76);
    lv_obj_set_pos(row, RIGHT_X, 104);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    /* จัดชิดล่างเพื่อให้ ฿ กับตัวเลขนั่งบนเส้นฐานเดียวกัน */
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(row, 10, 0);

    lv_obj_t *baht = makeLabel(row, "฿", &font_th_34, COL_ACCENT_2);
    lv_obj_set_style_pad_bottom(baht, 12, 0);   /* ยก ฿ ขึ้นให้สมดุลกับเลขตัวใหญ่ */

    g.amountLabel = makeLabel(row, "0.00", &font_num_64, COL_TXT_HI);
    lv_obj_set_style_text_letter_space(g.amountLabel, -1, 0);
}

void buildDetailCard(lv_obj_t *parent)
{
    /* สูงตามเนื้อหา เพราะบางบิลไม่มีส่วนลดหรือไม่คิดภาษี แถวนั้นจะถูกซ่อน */
    lv_obj_t *card = makeCard(parent, RIGHT_W, LV_SIZE_CONTENT, R_PANEL);
    lv_obj_set_pos(card, RIGHT_X, 192);
    lv_obj_set_style_pad_hor(card, 18, 0);
    lv_obj_set_style_pad_ver(card, 16, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card, 0, 0);

    g.rowSubtotal = makeDetailRow(card, COL_TXT_HI);
    g.rowDiscount = makeDetailRow(card, COL_SUCCESS);
    g.rowVat      = makeDetailRow(card, COL_TXT_HI);
    g.rowSatang   = makeDetailRow(card, COL_ACCENT_2);
}

void buildTimerRow(lv_obj_t *parent)
{
    lv_obj_t *row = makeBox(parent, RIGHT_W, 52);
    lv_obj_set_pos(row, RIGHT_X, 354);

    /* --- วงแหวนนับถอยหลัง --- */
    g.arc = lv_arc_create(row);
    lv_obj_set_size(g.arc, 52, 52);
    lv_obj_align(g.arc, LV_ALIGN_LEFT_MID, 0, 0);
    lv_arc_set_rotation(g.arc, 270);              /* เริ่มนับจากด้านบน */
    lv_arc_set_bg_angles(g.arc, 0, 360);
    lv_obj_remove_style(g.arc, nullptr, LV_PART_KNOB);   /* ไม่ต้องมีปุ่มลาก */
    lv_obj_clear_flag(g.arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(g.arc, 5, LV_PART_MAIN);
    lv_obj_set_style_arc_width(g.arc, 5, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(g.arc, COL_STROKE, LV_PART_MAIN);
    lv_obj_set_style_arc_color(g.arc, COL_ACCENT_2, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(g.arc, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(g.arc, 0, LV_PART_MAIN);

    g.timeCaption = makeLabel(row, "QR หมดอายุใน", &font_th_16, COL_TXT_LO);
    lv_obj_align(g.timeCaption, LV_ALIGN_LEFT_MID, 64, -11);

    g.timeLabel = makeLabel(row, "--:--", &font_th_26, COL_TXT_HI);
    lv_obj_align(g.timeLabel, LV_ALIGN_LEFT_MID, 64, 10);

    /* --- ชิปสถานะ ชิดขวา --- */
    lv_obj_t *chip = makeBox(row, LV_SIZE_CONTENT, 34);
    lv_obj_align(chip, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(chip, COL_SURFACE_2, 0);
    lv_obj_set_style_radius(chip, R_PILL, 0);
    lv_obj_set_style_pad_hor(chip, 14, 0);
    lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(chip, 9, 0);

    g.statusDot = makeBox(chip, 10, 10);
    lv_obj_set_style_radius(g.statusDot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(g.statusDot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(g.statusDot, COL_WARN, 0);
    startPulse(g.statusDot, animBgOpaCb, 255, 60, 750);

    g.statusText = makeLabel(chip, "รอรับชำระเงิน", &font_th_20, COL_TXT_MID);
}

void setState(State s);
void regenerateOrder();

void onCancelClicked(lv_event_t *)
{
    requestExit();
}

void buildButtons(lv_obj_t *parent)
{
    /* ปุ่มเดียวเต็มความกว้างคอลัมน์ - งานหลักของหน้านี้คือให้ลูกค้าสแกน ไม่ใช่กดปุ่ม */
    lv_obj_t *cancel = makeButton(parent, "ยกเลิกรายการ", RIGHT_W, 52, false);
    lv_obj_set_pos(cancel, RIGHT_X, 408);
    lv_obj_add_event_cb(cancel, onCancelClicked, LV_EVENT_CLICKED, nullptr);
    g.cancelLbl = lv_obj_get_child(cancel, 0);
}

/* ========================================================================== */
/*  แถบเตือนเงินเข้าที่ไม่ตรงรายการ                                            */
/* ========================================================================== */

void buildToast(lv_obj_t *parent)
{
    g.toast = makeBox(parent, LV_SIZE_CONTENT, 46);
    lv_obj_align(g.toast, LV_ALIGN_BOTTOM_MID, 0, -14);
    lv_obj_set_style_bg_opa(g.toast, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(g.toast, COL_WARN, 0);
    lv_obj_set_style_radius(g.toast, R_PILL, 0);
    lv_obj_set_style_pad_hor(g.toast, 20, 0);
    lv_obj_set_style_shadow_width(g.toast, 16, 0);
    lv_obj_set_style_shadow_color(g.toast, COL_WARN, 0);
    lv_obj_set_style_shadow_opa(g.toast, 110, 0);
    lv_obj_set_flex_flow(g.toast, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g.toast, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g.toast, 10, 0);
    lv_obj_add_flag(g.toast, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *icon = makeLabel(g.toast, LV_SYMBOL_WARNING, &font_th_20, COL_ON_CARD);
    lv_obj_set_style_pad_top(icon, 2, 0);
    g.toastText = makeLabel(g.toast, "", &font_th_20, COL_ON_CARD);
}

void hideToastCb(lv_timer_t *t)
{
    lv_timer_del(t);
    g.toastTimer = nullptr;
    if (g.toast != nullptr) {
        lv_obj_add_flag(g.toast, LV_OBJ_FLAG_HIDDEN);
    }
}

/**
 * เงินเข้าจริงแต่ไม่ตรงกับรายการที่รออยู่ ต้องให้พนักงานเห็น
 * (เทียบกับ broadcast type "orphan" ใน server.js)
 */
void showMismatchToast(int32_t satang)
{
    if (g.toast == nullptr) {
        return;
    }

    char buf[96];
    snprintf(buf, sizeof(buf), "ได้รับเงิน ฿%s ไม่ตรงกับรายการนี้",
             promptpay::formatSatang(satang).c_str());
    lv_label_set_text(g.toastText, buf);

    lv_obj_clear_flag(g.toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g.toast);

    if (g.toastTimer != nullptr) {
        lv_timer_del(g.toastTimer);
    }
    g.toastTimer = lv_timer_create(hideToastCb, 8000, nullptr);
}

/* ========================================================================== */
/*  กล่องยืนยันก่อนยกเลิกรายการ                                                 */
/* ========================================================================== */

void onConfirmNo(lv_event_t *)
{
    lv_obj_add_flag(g.confirm, LV_OBJ_FLAG_HIDDEN);
}

void onConfirmYes(lv_event_t *)
{
    LV_LOG_USER("ยกเลิกรายการ %s กลับไปหน้าเมนู", g.orderNo);
    leaveScreen(false);
}

void buildConfirmDialog(lv_obj_t *parent)
{
    g.confirm = makeBox(parent, SCR_W, SCR_H);
    lv_obj_set_pos(g.confirm, 0, 0);
    lv_obj_set_style_bg_color(g.confirm, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(g.confirm, 200, 0);
    lv_obj_add_flag(g.confirm, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g.confirm, LV_OBJ_FLAG_CLICKABLE);   /* กันกดทะลุไปข้างหลัง */

    lv_obj_t *card = makeCard(g.confirm, 460, 310, 28);
    lv_obj_center(card);
    lv_obj_set_style_shadow_width(card, 24, 0);
    lv_obj_set_style_shadow_color(card, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_opa(card, 140, 0);

    lv_obj_t *circle = makeBox(card, 72, 72);
    lv_obj_align(circle, LV_ALIGN_TOP_MID, 0, 26);
    lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(circle, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(circle, COL_WARN, 0);
    lv_obj_t *icon = makeLabel(circle, LV_SYMBOL_WARNING, &font_th_34, COL_ON_CARD);
    lv_obj_center(icon);

    lv_obj_t *title = makeLabel(card, "ยกเลิกรายการนี้?", &font_th_34, COL_TXT_HI);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 112);

    /* คำเตือนนี้สำคัญ: การกดยกเลิกตอนเงินกำลังโอนคือกรณีเดียวที่เสียหายจริง */
    lv_obj_t *body = makeLabel(card,
                               "ถ้าลูกค้าโอนเงินมาแล้ว อย่ากดยกเลิก\n"
                               "รออีกสักครู่ ระบบจะตัดยอดให้เอง",
                               &font_th_20, COL_TXT_MID);
    lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(body, LV_ALIGN_TOP_MID, 0, 164);

    lv_obj_t *no = makeButton(card, "รอต่อ", 196, 52, false);
    lv_obj_align(no, LV_ALIGN_BOTTOM_LEFT, 20, -24);
    lv_obj_add_event_cb(no, onConfirmNo, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *yes = makeButton(card, "ยืนยันยกเลิก", 196, 52, false);
    lv_obj_align(yes, LV_ALIGN_BOTTOM_RIGHT, -20, -24);
    styleAsDanger(yes);
    lv_obj_add_event_cb(yes, onConfirmYes, LV_EVENT_CLICKED, nullptr);
}

void showConfirm()
{
    lv_obj_clear_flag(g.confirm, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g.confirm);
}

/* ========================================================================== */
/*  หน้าจอ "ชำระเงินสำเร็จ"                                                    */
/* ========================================================================== */

void onDoneClicked(lv_event_t *)
{
    leaveScreen(true);
}

void autoBackCb(lv_timer_t *t)
{
    lv_timer_del(t);
    g.autoBack = nullptr;
    leaveScreen(true);
}

void buildSuccessOverlay(lv_obj_t *parent)
{
    g.overlay = makeBox(parent, SCR_W, SCR_H);
    lv_obj_set_pos(g.overlay, 0, 0);
    lv_obj_set_style_bg_color(g.overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(g.overlay, 200, 0);
    lv_obj_add_flag(g.overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g.overlay, LV_OBJ_FLAG_CLICKABLE);   /* กันไม่ให้กดทะลุไปข้างหลัง */

    g.overlayCard = makeCard(g.overlay, 440, 336, 28);
    lv_obj_center(g.overlayCard);
    lv_obj_set_style_shadow_width(g.overlayCard, 24, 0);
    lv_obj_set_style_shadow_color(g.overlayCard, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_opa(g.overlayCard, 140, 0);

    lv_obj_t *circle = makeBox(g.overlayCard, 88, 88);
    lv_obj_align(circle, LV_ALIGN_TOP_MID, 0, 30);
    lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(circle, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(circle, COL_SUCCESS, 0);
    lv_obj_set_style_shadow_width(circle, 18, 0);
    lv_obj_set_style_shadow_color(circle, COL_SUCCESS, 0);
    lv_obj_set_style_shadow_opa(circle, 120, 0);
    lv_obj_t *check = makeLabel(circle, LV_SYMBOL_OK, &font_th_34, COL_WHITE);
    lv_obj_center(check);

    lv_obj_t *title = makeLabel(g.overlayCard, "ชำระเงินสำเร็จ", &font_th_34, COL_TXT_HI);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 134);

    g.overlayAmt = makeLabel(g.overlayCard, "", &font_th_26, COL_SUCCESS);
    lv_obj_align(g.overlayAmt, LV_ALIGN_TOP_MID, 0, 184);

    g.overlayRef = makeLabel(g.overlayCard, "", &font_th_16, COL_TXT_LO);
    lv_obj_align(g.overlayRef, LV_ALIGN_TOP_MID, 0, 218);

    lv_obj_t *done = makeButton(g.overlayCard, "เสร็จสิ้น", 220, 50, true);
    lv_obj_align(done, LV_ALIGN_BOTTOM_MID, 0, -26);
    lv_obj_add_event_cb(done, onDoneClicked, LV_EVENT_CLICKED, nullptr);
}

void showSuccessOverlay(const char *referenceNo)
{
    char amt[48];
    snprintf(amt, sizeof(amt), "฿%s", promptpay::formatSatang(g.chargeSatang).c_str());
    lv_label_set_text(g.overlayAmt, amt);

    char ref[80];
    if (referenceNo != nullptr) {
        snprintf(ref, sizeof(ref), "เลขอ้างอิง %s", referenceNo);
    } else {
        /* ยังไม่ได้ต่อกับธนาคารจริง จึงออกเลขอ้างอิงภายในเครื่องไปก่อน */
        snprintf(ref, sizeof(ref), "เลขอ้างอิงภายใน %s-%08lX",
                 g.orderNo, static_cast<unsigned long>(lv_tick_get()));
    }
    lv_label_set_text(g.overlayRef, ref);

    lv_obj_clear_flag(g.overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g.overlay);

    lv_anim_t fade;
    lv_anim_init(&fade);
    lv_anim_set_var(&fade, g.overlay);
    lv_anim_set_exec_cb(&fade, animBgOpaCb);
    lv_anim_set_values(&fade, 0, 200);
    lv_anim_set_time(&fade, 220);
    lv_anim_start(&fade);

    const lv_coord_t restY = lv_obj_get_y(g.overlayCard);
    lv_anim_t slide;
    lv_anim_init(&slide);
    lv_anim_set_var(&slide, g.overlayCard);
    lv_anim_set_exec_cb(&slide, animYCb);
    lv_anim_set_values(&slide, restY + 40, restY);
    lv_anim_set_time(&slide, 320);
    lv_anim_set_path_cb(&slide, lv_anim_path_ease_out);
    lv_anim_start(&slide);

    lv_anim_t appear;
    lv_anim_init(&appear);
    lv_anim_set_var(&appear, g.overlayCard);
    lv_anim_set_exec_cb(&appear, animOpaCb);
    lv_anim_set_values(&appear, 0, 255);
    lv_anim_set_time(&appear, 260);
    lv_anim_start(&appear);

    /* กลับหน้าเมนูเองถ้าไม่มีใครกด เพื่อให้ลูกค้าคนถัดไปใช้ต่อได้ */
    if (g.autoBack != nullptr) {
        lv_timer_del(g.autoBack);
    }
    g.autoBack = lv_timer_create(autoBackCb, 10000, nullptr);
}

/* ========================================================================== */
/*  สถานะและตัวนับถอยหลัง                                                      */
/* ========================================================================== */

void setState(State s)
{
    g.state = s;

    switch (s) {
    case State::Idle:
        break;

    case State::Waiting:
        lv_obj_set_style_bg_color(g.statusDot, COL_WARN, 0);
        lv_label_set_text(g.statusText, "รอรับชำระเงิน");
        lv_obj_set_style_text_color(g.statusText, COL_TXT_MID, 0);
        lv_obj_set_style_arc_color(g.arc, COL_ACCENT_2, LV_PART_INDICATOR);
        lv_label_set_text(g.timeCaption, "QR หมดอายุใน");
        lv_label_set_text(g.cancelLbl, "ยกเลิกรายการ");
        lv_obj_add_flag(g.qrVeil, LV_OBJ_FLAG_HIDDEN);
        lv_timer_resume(g.countdown);
        break;

    case State::Expired:
        lv_timer_pause(g.countdown);
        g.remaining = 0;
        lv_arc_set_value(g.arc, 0);
        lv_obj_set_style_arc_color(g.arc, COL_DANGER, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(g.statusDot, COL_DANGER, 0);
        lv_label_set_text(g.statusText, "หมดเวลาชำระเงิน");
        lv_obj_set_style_text_color(g.statusText, COL_DANGER, 0);
        lv_label_set_text(g.timeCaption, "รายการนี้สิ้นสุดแล้ว");
        lv_label_set_text(g.timeLabel, "00:00");
        lv_label_set_text(g.cancelLbl, "กลับไปหน้าเมนู");
        lv_obj_clear_flag(g.qrVeil, LV_OBJ_FLAG_HIDDEN);
        break;

    case State::Paid:
        lv_timer_pause(g.countdown);
        lv_obj_set_style_bg_color(g.statusDot, COL_SUCCESS, 0);
        lv_label_set_text(g.statusText, "ชำระเงินแล้ว");
        lv_obj_set_style_text_color(g.statusText, COL_SUCCESS, 0);
        lv_obj_set_style_arc_color(g.arc, COL_SUCCESS, LV_PART_INDICATOR);
        lv_label_set_text(g.timeCaption, "รับชำระเรียบร้อย");
        lv_label_set_text(g.cancelLbl, "เสร็จสิ้น");
        break;
    }
}

void countdownCb(lv_timer_t *)
{
    if (g.remaining == 0) {
        setState(State::Expired);
        return;
    }
    g.remaining--;

    lv_arc_set_value(g.arc, static_cast<int16_t>(g.remaining));
    lv_label_set_text_fmt(g.timeLabel, "%02u:%02u", g.remaining / 60, g.remaining % 60);

    /* เหลือน้อยกว่าหนึ่งนาทีให้เปลี่ยนเป็นสีเหลืองเตือน */
    if (g.state == State::Waiting) {
        const bool urgent = (g.remaining <= 60);
        lv_obj_set_style_arc_color(g.arc, urgent ? COL_WARN : COL_ACCENT_2, LV_PART_INDICATOR);
        lv_obj_set_style_text_color(g.timeLabel, urgent ? COL_WARN : COL_TXT_HI, 0);
    }
}

/* ========================================================================== */
/*  อัปเดตเนื้อหาตามบิลปัจจุบัน                                                 */
/* ========================================================================== */

/** เขียนค่าลงแถวรายละเอียด และซ่อนแถวที่ไม่เกี่ยวกับบิลนี้ */
void setRow(const Row &r, bool visible, const char *label, const char *value)
{
    if (!visible) {
        lv_obj_add_flag(r.row, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_clear_flag(r.row, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(r.label, label);
    lv_label_set_text(r.value, value);
}

void refreshDetails()
{
    char buf[64];
    char label[56];

    /**
     * คิดทุกแถวเป็นสตางค์จำนวนเต็ม แล้วให้ VAT รับเศษที่เหลือจากการปัด
     * ถ้าปัดแยกทีละแถว ผลบวกบนจออาจไม่ตรงกับยอดรวมอยู่หนึ่งสตางค์
     */
    const int32_t subSat  = promptpay::toSatang(g.order.subtotal);
    const int32_t discSat = promptpay::toSatang(g.order.discount);
    const int32_t baseSat = g.order.baseSatang();

    snprintf(label, sizeof(label), "ยอดสินค้า (%d ชิ้น)", g.order.itemCount);
    snprintf(buf, sizeof(buf), "฿%s", promptpay::formatSatang(subSat).c_str());
    setRow(g.rowSubtotal, true, label, buf);

    snprintf(buf, sizeof(buf), "-฿%s", promptpay::formatSatang(discSat).c_str());
    setRow(g.rowDiscount, discSat > 0, "ส่วนลด", buf);

    if (g.order.vatRate > 0.0) {
        if (g.order.vatIncluded) {
            /* ราคารวมภาษีแล้ว แถวนี้เป็นข้อมูลประกอบ ไม่ได้บวกเพิ่มเข้ายอด */
            snprintf(label, sizeof(label), "ภาษีมูลค่าเพิ่ม %g%% (รวมในราคาแล้ว)",
                     g.order.vatRate * 100.0);
            snprintf(buf, sizeof(buf), "฿%s",
                     promptpay::formatSatang(promptpay::toSatang(g.order.vat())).c_str());
        } else {
            snprintf(label, sizeof(label), "ภาษีมูลค่าเพิ่ม %g%%", g.order.vatRate * 100.0);
            snprintf(buf, sizeof(buf), "฿%s",
                     promptpay::formatSatang(baseSat - subSat + discSat).c_str());
        }
        setRow(g.rowVat, true, label, buf);
    } else {
        setRow(g.rowVat, false, "", "");
    }

    /**
     * เศษสตางค์ที่บวกเข้าไปเพื่อใช้ยอดเงินเป็นตัวระบุออเดอร์
     * ต้องแสดงให้เห็น ไม่งั้นลูกค้าจะเห็นยอดรวมไม่ตรงกับผลบวกของรายการข้างบน
     */
    snprintf(buf, sizeof(buf), "+฿%s",
             promptpay::formatSatang(g.chargeSatang - baseSat).c_str());
    setRow(g.rowSatang, true, "เศษอ้างอิงรายการ", buf);
}

/** สร้าง payload ใหม่แล้วยัดลง QR */
void refreshQr()
{
    const std::string payload = promptpay::build(
        g.cfg.promptpayId, g.cfg.promptpayType, g.chargeSatang);

    if (payload.empty()) {
        LV_LOG_ERROR("สร้าง payload พร้อมเพย์ไม่สำเร็จ - ตรวจ PROMPTPAY_ID ใน app_config.h");
        return;
    }
    lv_qrcode_update(g.qr, payload.c_str(), payload.size());
    LV_LOG_USER("payload พร้อมเพย์: %s", payload.c_str());
}

/**
 * ออกออเดอร์ใบใหม่: สุ่มเศษสตางค์ใหม่ สร้าง QR ใหม่ แล้วเริ่มนับเวลาใหม่
 *
 * ต้องเปลี่ยนเศษสตางค์ทุกครั้ง ไม่ใช่แค่รีเซ็ตนาฬิกา ไม่งั้นเงินที่โอนเข้ามา
 * สำหรับ QR ใบเก่าที่หมดอายุไปแล้ว จะถูกนับเป็นการจ่ายของใบใหม่
 */
void regenerateOrder()
{
    g.chargeSatang = g.order.baseSatang() + pickSatang();
    g.remaining    = g.cfg.expirySec;

    lv_label_set_text(g.amountLabel, promptpay::formatSatang(g.chargeSatang).c_str());
    lv_label_set_text(g.orderLabel, g.orderNo);
    refreshDetails();
    refreshQr();

    lv_arc_set_range(g.arc, 0, static_cast<int16_t>(g.cfg.expirySec));
    lv_arc_set_value(g.arc, static_cast<int16_t>(g.remaining));
    lv_label_set_text_fmt(g.timeLabel, "%02u:%02u", g.remaining / 60, g.remaining % 60);
    lv_obj_set_style_text_color(g.timeLabel, COL_TXT_HI, 0);

    LV_LOG_USER("ออเดอร์ %s รอยอด %d สตางค์", g.orderNo, static_cast<int>(g.chargeSatang));
    setState(State::Waiting);
}

}  // namespace

/* ========================================================================== */
/*  API สาธารณะ                                                                */
/* ========================================================================== */

void ui_payment_init(const TerminalConfig &config, PaymentExitCb onExit)
{
    g.cfg    = config;
    g.onExit = onExit;

    g.screen = lv_obj_create(nullptr);
    lv_obj_clear_flag(g.screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(g.screen, COL_BG, 0);
    lv_obj_set_style_bg_grad_color(g.screen, COL_BG_GRAD, 0);
    lv_obj_set_style_bg_grad_dir(g.screen, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_pad_all(g.screen, 0, 0);

    buildTopBar(g.screen);
    buildQrCard(g.screen);
    buildAmountBlock(g.screen);
    buildDetailCard(g.screen);
    buildTimerRow(g.screen);
    buildButtons(g.screen);
    buildToast(g.screen);
    buildConfirmDialog(g.screen);
    buildSuccessOverlay(g.screen);   /* สร้างท้ายสุด จะได้ทับตัวอื่นเวลาแสดงผล */

    g.countdown = lv_timer_create(countdownCb, 1000, nullptr);
    lv_timer_pause(g.countdown);
    g.state = State::Idle;
}

void ui_payment_start(const PaymentOrder &order)
{
    g.order = order;
    snprintf(g.orderNo, sizeof(g.orderNo), "%s",
             order.orderNo != nullptr ? order.orderNo : "-");

    if (g.autoBack != nullptr) {
        lv_timer_del(g.autoBack);
        g.autoBack = nullptr;
    }
    lv_obj_add_flag(g.overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g.confirm, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g.toast, LV_OBJ_FLAG_HIDDEN);

    regenerateOrder();

    lv_scr_load_anim(g.screen, LV_SCR_LOAD_ANIM_MOVE_LEFT, 220, 0, false);
}

void ui_payment_mark_paid(const char *referenceNo)
{
    if (g.state == State::Paid) {
        return;
    }
    setState(State::Paid);
    showSuccessOverlay(referenceNo);
}

int32_t ui_payment_expected_satang()
{
    return g.chargeSatang;
}

bool ui_payment_is_waiting()
{
    return g.state == State::Waiting;
}

bool ui_payment_submit(int32_t satang, const char *referenceNo)
{
    if (g.state != State::Waiting || satang != g.chargeSatang) {
        LV_LOG_WARN("เงินเข้า %d สตางค์ แต่กำลังรอ %d สตางค์",
                    static_cast<int>(satang), static_cast<int>(g.chargeSatang));
        /* เตือนเฉพาะตอนหน้าชำระเงินแสดงอยู่ ไม่งั้นแถบจะไปโผล่ผิดหน้า */
        if (g.state != State::Idle) {
            showMismatchToast(satang);
        }
        return false;
    }

    ui_payment_mark_paid(referenceNo);
    return true;
}

void ui_payment_set_link(bool wifi, bool broker, bool readerOnline)
{
    if (g.linkIcon == nullptr) {
        return;
    }

    /**
     * แสดงชั้นที่พังชั้นแรกสุด เพื่อให้รู้ว่าต้องไปแก้ตรงไหน
     * ครบทั้งสามชั้นเท่านั้นถึงจะรับเงินอัตโนมัติได้จริง
     */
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

    lv_obj_set_style_text_color(g.linkIcon, color, 0);
    lv_label_set_text(g.linkText, text);
}
