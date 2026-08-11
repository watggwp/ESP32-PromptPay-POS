#include "promptpay.h"

#include <math.h>
#include <stdio.h>

namespace promptpay {
namespace {

/* ---- รหัสฟิลด์ตามสเปก EMVCo / มาตรฐาน QR พร้อมเพย์ ---------------------- */
constexpr const char *ID_PAYLOAD_FORMAT   = "00";  // เวอร์ชันของรูปแบบ payload
constexpr const char *ID_POI_METHOD       = "01";  // static / dynamic
constexpr const char *ID_MERCHANT_INFO    = "29";  // กลุ่มข้อมูลบัญชีพร้อมเพย์
constexpr const char *ID_CURRENCY         = "53";
constexpr const char *ID_AMOUNT           = "54";
constexpr const char *ID_COUNTRY          = "58";
constexpr const char *ID_CRC              = "63";

/* ฟิลด์ย่อยภายในกลุ่ม 29 */
constexpr const char *SUB_AID             = "00";
constexpr const char *SUB_MOBILE          = "01";
constexpr const char *SUB_NATIONAL_ID     = "02";
constexpr const char *SUB_EWALLET         = "03";

constexpr const char *PROMPTPAY_AID       = "A000000677010111";
constexpr const char *CURRENCY_THB        = "764";   // ISO 4217
constexpr const char *COUNTRY_TH          = "TH";    // ISO 3166-1 alpha-2
constexpr const char *POI_STATIC          = "11";    // QR ใช้ซ้ำได้ (ไม่ระบุยอด)
constexpr const char *POI_DYNAMIC         = "12";    // QR ครั้งเดียว (ระบุยอด)

/** เก็บเฉพาะตัวเลข ทิ้งขีด เว้นวรรค วงเล็บ ฯลฯ */
std::string digitsOnly(const char *s)
{
    std::string out;
    if (s == nullptr) {
        return out;
    }
    for (const char *p = s; *p != '\0'; ++p) {
        if (*p >= '0' && *p <= '9') {
            out.push_back(*p);
        }
    }
    return out;
}

/** ประกอบฟิลด์รูปแบบ ID + ความยาว 2 หลัก + ค่า */
std::string tlv(const char *id, const std::string &value)
{
    /* สเปกกำหนดความยาวเป็นเลข 2 หลัก ค่าจึงยาวได้ไม่เกิน 99 ตัวอักษร */
    if (value.size() > 99) {
        return std::string();
    }
    char len[3];
    snprintf(len, sizeof(len), "%02u", static_cast<unsigned>(value.size()));
    return std::string(id) + len + value;
}

/**
 * แปลงเบอร์มือถือให้อยู่ในรูป 13 หลักตามสเปก: "0066" + เบอร์ 9 หลัก (ตัด 0 นำหน้า)
 * เช่น 081-234-5678 -> 0066812345678
 */
std::string normalizeMobile(const std::string &digits)
{
    if (digits.size() == 10 && digits[0] == '0') {
        return "0066" + digits.substr(1);          // 0812345678
    }
    if (digits.size() == 9) {
        return "0066" + digits;                    // 812345678
    }
    if (digits.size() == 11 && digits.compare(0, 2, "66") == 0) {
        return "00" + digits;                      // 66812345678
    }
    if (digits.size() == 13 && digits.compare(0, 4, "0066") == 0) {
        return digits;                             // ปกติอยู่แล้ว
    }
    return std::string();                          // รูปแบบไม่ถูกต้อง
}

}  // namespace

uint16_t crc16(const char *data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; ++i) {
        crc ^= static_cast<uint16_t>(static_cast<uint8_t>(data[i])) << 8;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021)
                                 : static_cast<uint16_t>(crc << 1);
        }
    }
    return crc;
}

std::string build(const char *target, Target type, int32_t satang)
{
    const std::string digits = digitsOnly(target);

    /* --- กลุ่มข้อมูลบัญชีพร้อมเพย์ (ฟิลด์ 29) --- */
    std::string account;
    switch (type) {
    case Target::Mobile: {
        const std::string mobile = normalizeMobile(digits);
        if (mobile.empty()) {
            return std::string();
        }
        account = tlv(SUB_MOBILE, mobile);
        break;
    }
    case Target::NationalID:
        if (digits.size() != 13) {
            return std::string();
        }
        account = tlv(SUB_NATIONAL_ID, digits);
        break;

    case Target::EWallet:
        if (digits.size() != 15) {
            return std::string();
        }
        account = tlv(SUB_EWALLET, digits);
        break;

    default:
        return std::string();
    }

    const bool hasAmount = (satang > 0);

    std::string payload;
    payload += tlv(ID_PAYLOAD_FORMAT, "01");
    payload += tlv(ID_POI_METHOD, hasAmount ? POI_DYNAMIC : POI_STATIC);
    payload += tlv(ID_MERCHANT_INFO, tlv(SUB_AID, PROMPTPAY_AID) + account);
    payload += tlv(ID_CURRENCY, CURRENCY_THB);
    if (hasAmount) {
        /* ประกอบจากจำนวนเต็ม ไม่ผ่าน float เพื่อไม่ให้ยอดใน QR เพี้ยนแม้สตางค์เดียว */
        char buf[24];
        snprintf(buf, sizeof(buf), "%ld.%02ld",
                 static_cast<long>(satang / 100), static_cast<long>(satang % 100));
        payload += tlv(ID_AMOUNT, buf);   // ห้ามมีตัวคั่นหลักพัน
    }
    payload += tlv(ID_COUNTRY, COUNTRY_TH);

    /* --- CRC คำนวณครอบคลุม "6304" ด้วย แล้วจึงต่อค่า checksum 4 หลักท้าย --- */
    payload += ID_CRC;
    payload += "04";
    char crcHex[5];
    snprintf(crcHex, sizeof(crcHex), "%04X", crc16(payload.c_str(), payload.size()));
    payload += crcHex;

    return payload;
}

std::string build(const char *target, Target type, double amountBaht)
{
    return build(target, type, toSatang(amountBaht));
}

int32_t toSatang(double amountBaht)
{
    return static_cast<int32_t>(llround(amountBaht * 100.0));
}

std::string formatAmount(double amountBaht)
{
    return formatSatang(toSatang(amountBaht));
}

std::string formatSatang(int32_t satang)
{
    const bool negative = (satang < 0);
    const long abs_satang = negative ? -static_cast<long>(satang) : static_cast<long>(satang);

    char raw[32];
    snprintf(raw, sizeof(raw), "%ld.%02ld", abs_satang / 100, abs_satang % 100);

    const std::string s(raw);
    const size_t dot = s.find('.');
    const std::string intPart = s.substr(0, dot);
    const std::string frac = s.substr(dot);          // รวมจุดมาด้วย

    /* แทรกคอมมาคั่นหลักพันจากขวาไปซ้าย */
    std::string grouped;
    const size_t n = intPart.size();
    for (size_t i = 0; i < n; ++i) {
        if (i > 0 && (n - i) % 3 == 0) {
            grouped.push_back(',');
        }
        grouped.push_back(intPart[i]);
    }
    return (negative ? "-" : "") + grouped + frac;
}

}  // namespace promptpay
