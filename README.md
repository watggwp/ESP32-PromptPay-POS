<div align="center">

# 💳 ตู้ขายสินค้า QR พร้อมเพย์ (PromptPay POS Terminal)

**หน้าตู้ขายของอัตโนมัติบนจอสัมผัส 4.3 นิ้ว — เลือกสินค้า จ่ายด้วย QR พร้อมเพย์ แล้วตัดยอดเองอัตโนมัติ**

[![BASED ON](https://img.shields.io/badge/BASED_ON-watggwp%2FPromptPay--Mail--To--MQTT-181717?style=for-the-badge&logo=github)](https://github.com/watggwp/PromptPay-Mail-To-MQTT)
[![C++](https://img.shields.io/badge/C%2B%2B-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)](#)

[![ESP32-S3](https://img.shields.io/badge/ESP32--S3-E7352C?style=for-the-badge&logo=espressif&logoColor=white)](#)
[![PlatformIO](https://img.shields.io/badge/PlatformIO-FF7F00?style=for-the-badge&logo=platformio&logoColor=white)](#)
[![Arduino](https://img.shields.io/badge/Arduino-00979D?style=for-the-badge&logo=arduino&logoColor=white)](#)
[![LVGL](https://img.shields.io/badge/LVGL-8.4-4C8BF5?style=for-the-badge)](#)
[![MQTT](https://img.shields.io/badge/MQTT-660066?style=for-the-badge&logo=mqtt&logoColor=white)](#)

</div>

---

## ภาพรวม

โปรเจกต์นี้คือ **ฝั่งหน้าตู้ (terminal)** ของระบบรับชำระเงินพร้อมเพย์
ทำงานคู่กับ **[watggwp/PromptPay-Mail-To-MQTT](https://github.com/watggwp/PromptPay-Mail-To-MQTT)** ซึ่งเป็นฝั่งหลังบ้าน
ที่คอยอ่านเมลแจ้งเงินเข้าของธนาคารแล้วส่งเข้า MQTT

ธนาคารไทยส่วนใหญ่ไม่มี API ให้ร้านค้ารายย่อยเรียกเช็คยอด ระบบนี้เลยใช้
**เมลแจ้งเตือนเงินเข้า** เป็นตัวยืนยันการชำระแทน โดยไม่ต้องเสียค่าธรรมเนียม payment gateway

> **ตู้นี้ต่อ MQTT broker ตรง ๆ ไม่ต้องพึ่ง `server.js`**
> `server.js` ในโปรเจกต์หลังบ้านมีไว้แก้ปัญหาที่เบราว์เซอร์ต่อ MQTT ผ่าน TCP ไม่ได้
> ซึ่ง ESP32 ไม่มีข้อจำกัดนั้น จะรันหรือไม่รัน `server.js` ก็ได้

```mermaid
flowchart LR
    U([ลูกค้า]) -->|เลือกสินค้าบนจอ| E[ESP32-S3<br/>ตู้นี้]
    E -->|แสดง QR ระบุยอด| U
    U -->|สแกนจ่ายผ่านแอปธนาคาร| B[(ธนาคาร)]
    B -->|เมลแจ้งเงินเข้า| G[(กล่องเมล IMAP)]
    G -->|IDLE push| M[main.js<br/>PromptPay-Mail-To-MQTT]
    M -->|publish qos 1<br/>payment/scb| Q{{MQTT broker}}
    Q -->|subscribe| E
    E -->|ชำระสำเร็จ| U
```

---

## หลักการทำงาน

### 1. ใช้ "เศษสตางค์" เป็นตัวระบุออเดอร์

เมลแจ้งเตือนของธนาคารบอกแค่ **ยอดเงิน** ไม่มีเลขออเดอร์มาด้วย
ระบบจึงบวกเศษสตางค์สุ่มเข้าไปในยอด ทำให้ยอดเงินเองกลายเป็นตัวระบุออเดอร์

```
ลาเต้ 65 + เค้ก 85 = 150.00 บาท  →  ให้ลูกค้าโอน 150.37 บาท
                                       └─ เศษอ้างอิงที่สุ่มได้ (0-50 สตางค์)
```

พอเมลแจ้ง "150.37 บาท" เข้ามา ตู้รู้ทันทีว่าเป็นบิลของตัวเอง

เศษที่บวกเข้าไปจะ**แสดงเป็นแถวหนึ่งในใบเสร็จ**บนจอ ไม่ได้ซ่อน
ไม่งั้นลูกค้าจะเห็นยอดรวมไม่ตรงกับผลบวกของรายการข้างบน

> ค่า `SATANG_MIN=0` / `SATANG_MAX=50` = 51 ช่อง
> ถ้ามีหลายตู้ใช้บัญชีพร้อมเพย์เดียวกัน **ต้องแบ่งช่วงไม่ให้ทับกัน**
> เช่น ตู้ 1 ใช้ 0–24, ตู้ 2 ใช้ 25–49 ไม่งั้นสองตู้อาจรอยอดเดียวกันแล้วนับเงินก้อนเดียวเป็นของทั้งคู่

### 2. คิดเงินเป็นจำนวนเต็มหน่วยสตางค์ตลอดทาง

`25.37 != 25.37` เกิดขึ้นได้จริงในเลขทศนิยมฐานสอง เงินจึงถูกเก็บและเทียบเป็น
`int32_t` หน่วยสตางค์ตั้งแต่ตะกร้า → QR payload → เทียบกับยอดที่ได้จาก MQTT

### 3. กันนับเงินซ้ำ

MQTT QoS 1 เป็น *at-least-once* และตัวอ่านเมลจะส่งใหม่ถ้า publish ไม่สำเร็จ
ตู้จึงจำ `id` ของ 32 รายการล่าสุด (hash 32 บิตแบบวงกลม) แล้วข้ามรายการที่เคยเห็นแล้ว

### 4. เงินเข้าที่ไม่ตรงบิล ต้องไม่เงียบหาย

ถ้าได้รับเงินที่ไม่ตรงกับยอดที่รออยู่ จอจะขึ้นแถบเตือนสีเหลืองให้พนักงานเห็น
แทนที่จะทิ้งไปเงียบ ๆ

---

## หน้าจอ

### หน้าเลือกสินค้า

```
┌────────────────────────────────────────────────────────────┐
│ SYNTECH minimart                     ((•)) พร้อมรับเงิน   │
├──────────────────────────────────┬─────────────────────────┤
│ ┌──────┐┌──────┐┌──────┐         │ ตะกร้า          3 ชิ้น  │
│ │ลาเต้เย็น②││อเมริกาโน่││มอคค่าเย็น│      │                         │
│ │  ฿65 ││  ฿55 ││  ฿70 │         │ ลาเต้เย็น         ฿130  │
│ └──────┘└──────┘└──────┘         │ [-] 2 [+]      ฿65 x 2  │
│ ┌──────┐┌──────┐┌──────┐         │ เค้กช็อกโกแลต     ฿85   │
│ │คาปูชิโน่││ชาเขียวนม││ชาไทยเย็น│      │ [-] 1 [+]      ฿85 x 1  │
│ └──────┘└──────┘└──────┘         │ ─────────────────────── │
│ ┌──────┐┌──────┐┌──────┐         │ รวมทั้งสิ้น    ฿215.00  │
│ │โกโก้ ││น้ำส้ม││น้ำเปล่า│  ↕ เลื่อนได้ │ [ ล้าง ] [ ชำระเงิน ]  │
│ └──────┘└──────┘└──────┘         │                         │
└──────────────────────────────────┴─────────────────────────┘
```

- แตะการ์ด = เพิ่ม 1 ชิ้น (มีป้ายจำนวนวงกลมขึ้นมุมขวาบน)
- ปุ่ม −/+ ในตะกร้าปรับจำนวน · ปุ่มล้างเททิ้งทั้งหมด
- ตะกร้าว่าง → ปุ่มชำระเงินจะจางและกดไม่ได้

### หน้าชำระเงิน

```
┌────────────────────────────────────────────────────────────┐
│ ← │ SYNTECH minimart                  ((•)) พร้อมรับเงิน   │
├──────────────────────┬─────────────────────────────────────┤
│  ╔══ พร้อมเพย์ ══╗   │ ยอดที่ต้องชำระ                #1001  │
│  ║  ┌────────┐   ║   │ ฿ 215.37                            │
│  ║  │   QR   │   ║   │ ┌─────────────────────────────────┐ │
│  ║  └────────┘   ║   │ │ ยอดสินค้า (3 ชิ้น)      ฿215.00 │ │
│  ║ สแกนด้วยแอป   ║   │ │ ภาษี 7% (รวมในราคาแล้ว)  ฿14.07 │ │
│  ║   ธนาคาร      ║   │ │ เศษอ้างอิงรายการ         +฿0.37 │ │
│  ╚═══════════════╝   │ └─────────────────────────────────┘ │
│                      │ ◔ QR หมดอายุใน 04:32  ● รอรับชำระ   │
│                      │ [        ยกเลิกรายการ        ]      │
└──────────────────────┴─────────────────────────────────────┘
```

**ชิปสถานะมุมขวาบน** บอกชั้นที่พังชั้นแรกสุด เพื่อให้รู้ว่าต้องไปแก้ตรงไหน:

`ไม่มีเน็ต` → `ต่อเซิร์ฟเวอร์ไม่ได้` → `ตัวอ่านเมลออฟไลน์` → `พร้อมรับเงิน`

**ปุ่มล่างเปลี่ยนตามสถานะ:**

| สถานะ | ปุ่ม | กดแล้ว |
|---|---|---|
| รอรับเงิน | ยกเลิกรายการ | ถามยืนยันก่อน |
| QR หมดอายุ | กลับไปหน้าเมนู | ออกทันที |
| ชำระแล้ว | เสร็จสิ้น | ออกทันที |

การยกเลิกตอนรอเงินต้องยืนยันในกล่องซ้อนก่อน เพราะถ้ากดพลาดตอนลูกค้ากำลังโอน
เงินจะเข้าบัญชีจริงแต่ตู้ไม่ได้รออยู่แล้ว กลายเป็นยอดค้างที่ต้องตามคืนเอง

---

## ฮาร์ดแวร์

| | |
|---|---|
| บอร์ด | [Waveshare ESP32-S3-Touch-LCD-4.3B](https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-4.3B) |
| โมดูล | ESP32-S3-WROOM-1-**N16R8** (16 MB Flash / 8 MB Octal PSRAM) |
| จอ | ST7262 RGB565 16-bit ขนาด 800×480 |
| ทัชสกรีน | GT911 capacitive 5 จุด (I²C: SDA=8, SCL=9, INT=4) |
| I/O expander | CH422G (คุมไฟแบ็คไลต์ + reset ของจอและทัช) |

> ขาและไทม์มิ่งทั้งหมด**ไม่ได้กำหนดในโปรเจกต์นี้** มาจากพรีเซ็ต
> `BOARD_WAVESHARE_ESP32_S3_TOUCH_LCD_4_3_B` ในไลบรารี ESP32_Display_Panel

---

## ไลบรารีที่ใช้

pin เวอร์ชันไว้ทั้งหมดใน [`platformio.ini`](platformio.ini) เพื่อไม่ให้ build พังตอน upstream เปลี่ยน API

| ไลบรารี | เวอร์ชัน | หน้าที่ |
|---|---|---|
| [ESP32_Display_Panel](https://github.com/esp-arduino-libs/ESP32_Display_Panel) | v1.0.4 | ไดรเวอร์จอ/ทัช พร้อมพรีเซ็ตบอร์ด |
| [ESP32_IO_Expander](https://github.com/esp-arduino-libs/ESP32_IO_Expander) | v1.1.0 | ขับ CH422G |
| [esp-lib-utils](https://github.com/esp-arduino-libs/esp-lib-utils) | v0.2.0 | ตัวช่วยภายในของสองตัวข้างบน |
| [LVGL](https://github.com/lvgl/lvgl) | v8.4.0 | ระบบ GUI (ใช้ `lv_qrcode` วาด QR) |
| [PubSubClient](https://github.com/knolleary/pubsubclient) | ^2.8 | MQTT client |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) | ^7.2 | แกะ payload จาก MQTT |

**Platform:** ใช้ [pioarduino](https://github.com/pioarduino/platform-espressif32) แทน `espressif32` ตัวทางการ
เพราะตัวทางการยังไม่รองรับ Arduino v3.1.x

> ⚠️ `platform_packages` ต้องใช้ `framework-arduinoespressif32-libs` **ตัวลงท้าย `-h`**
> (high-performance) ไม่งั้นภาพบนจอ RGB จะไหล (drift)

---

## ฟอนต์ไทย

LVGL ไม่มีฟอนต์ไทยมาให้ ต้องแปลง `.ttf` เป็นบิตแมปก่อน ไม่งั้นข้อความไทยจะกลายเป็นกล่องเปล่า
โปรเจกต์นี้แปลงไว้ให้แล้วใน [`src/fonts/`](src/fonts/) — ใช้ **[Sarabun](https://github.com/cadsondemak/Sarabun)** (สัญญาอนุญาต SIL OFL)

| ฟอนต์ | น้ำหนัก | ขนาด | ใช้กับ |
|---|---|---|---|
| `font_th_16` | Regular | 16 px | ข้อความกำกับ / หมายเหตุ |
| `font_th_20` | Regular | 20 px | เนื้อความทั่วไป |
| `font_th_26` | SemiBold | 26 px | หัวข้อ / ปุ่ม |
| `font_th_34` | Bold | 34 px | หัวเรื่องใหญ่ |
| `font_num_64` | Bold | 64 px | ยอดเงิน (ตัวเลข + ฿ เท่านั้น เพื่อประหยัดแฟลช) |

ทุกฟอนต์ผนวกสัญลักษณ์ FontAwesome ของ LVGL ไว้ในตัวเดียวกัน จึงเขียน
`LV_SYMBOL_OK` ปนกับข้อความไทยใน label เดียวกันได้เลย

**สร้างใหม่** (ต้องมี Node.js — สคริปต์เรียก `lv_font_conv` ผ่าน `npx`):

```powershell
powershell -ExecutionPolicy Bypass -File tools\gen_fonts.ps1
```

ถ้าเพิ่ม/ลบฟอนต์ ต้องแก้ `LV_FONT_CUSTOM_DECLARE` ใน [`src/lv_conf.h`](src/lv_conf.h) ด้วย

> **ข้อจำกัด:** LVGL วางกลิฟเรียงกันตรง ๆ ไม่มี text shaping เต็มรูปแบบ
> สระบนกับวรรณยุกต์ที่ซ้อนกันสองชั้น (เช่น "ที่") อาจเหลื่อมเล็กน้อยในบางขนาด

---

## การติดตั้ง

### สิ่งที่ต้องมีก่อน

1. **MQTT broker** ที่ทั้งตู้และตัวอ่านเมลเห็นได้ (เช่น Mosquitto)
2. **[watggwp/PromptPay-Mail-To-MQTT](https://github.com/watggwp/PromptPay-Mail-To-MQTT)** รันอยู่ (อย่างน้อยต้องรัน `main.js`)
3. [VS Code](https://code.visualstudio.com/) + [PlatformIO IDE](https://platformio.org/install/ide?install=vscode)
4. บัญชีพร้อมเพย์ที่**ผูกกับกล่องเมลเดียวกัน**กับที่ `main.js` เฝ้าอยู่

### ขั้นตอน

**1. โคลนโปรเจกต์**

```bash
git clone <repo-url>
cd ESP32-S3-Touch-LCD-4.3B
```

**2. ตั้งค่าเครื่อง** — แก้ [`src/net/app_config.h`](src/net/app_config.h)

```c
#define WIFI_SSID       "ชื่อ WiFi ของคุณ"
#define WIFI_PASSWORD   "รหัสผ่าน"

#define MQTT_HOST       "192.168.1.100"   // ที่อยู่ broker
#define MQTT_PORT       1883
#define MQTT_USER       "user"
#define MQTT_PASS       "pass"

#define PROMPTPAY_ID    "0812345678"      // เบอร์พร้อมเพย์ที่รับเงิน
```

> ⚠️ ไฟล์นี้มีรหัสผ่าน ถูกใส่ไว้ใน `.gitignore` แล้ว **อย่า commit**

**3. คอมไพล์และอัปโหลด**

```bash
pio run                 # คอมไพล์อย่างเดียว
pio run -t upload       # อัปโหลดลงบอร์ด
pio device monitor      # ดู log
```

**4. ตรวจว่าทำงานถูก** — ใน monitor ควรเห็นตามลำดับนี้

```
=== เริ่มต้นระบบชำระเงิน ===
กำลังเริ่มต้นบอร์ด...
กำลังเริ่มต้น LVGL...
กำลังสร้างหน้าจอ...
พร้อมขาย มีสินค้า 12 รายการ
[WiFi] ต่อแล้ว IP=192.168.1.55
[MQTT] ต่อแล้ว subscribe: payment/scb, payment/status
[MQTT] ตัวอ่านเมล: online          ← ขึ้นก็ต่อเมื่อ main.js รันอยู่
```

บนจอ ชิปมุมขวาบนควรไล่จาก **ไม่มีเน็ต** → **พร้อมรับเงิน** ภายในไม่กี่วินาที

---

## ค่าที่ต้องตรงกันสองฝั่ง

ถ้าค่าเหล่านี้ไม่ตรงกัน ตู้จะไม่ได้ยินเงินเข้า

| [`src/net/app_config.h`](src/net/app_config.h) (ตู้) | `.env` (หลังบ้าน) | หมายเหตุ |
|---|---|---|
| `MQTT_TOPIC_PAYMENT` | `MQTT_TOPIC` | ค่าเริ่มต้น `payment/scb` |
| `MQTT_TOPIC_STATUS` | `MQTT_STATUS_TOPIC` | ค่าเริ่มต้น `payment/status` |
| `MQTT_HOST` / `MQTT_PORT` | `MQTT_URL` | ต้องเป็น broker ตัวเดียวกัน |
| `MQTT_USER` / `MQTT_PASS` | `MQTT_USER` / `MQTT_PASS` | |
| `PROMPTPAY_ID` | `PROMPTPAY_ID` | ต้องผูกกับบัญชีที่ส่งเมลแจ้งเตือน |
| `SATANG_MIN` / `SATANG_MAX` | `SATANG_MIN` / `SATANG_MAX` | |
| `ORDER_EXPIRY_SEC` | `ORDER_TTL_MINUTES` | `300` วินาที = `5` นาที |
| `MQTT_CLIENT_ID` | `MQTT_CLIENT_ID_READER` / `_WEB` | **ต้องไม่ซ้ำกัน** ไม่งั้น broker จะเตะกันไปมาไม่จบ |

---

## แก้เมนูและราคา

แก้ตาราง `kMenu` ใน [`src/main.cpp`](src/main.cpp) ที่เดียว — ราคาเป็นบาท ใส่ทศนิยมได้

```cpp
static const MenuItem kMenu[] = {
    {"ลาเต้เย็น",       65.00},
    {"เค้กช็อกโกแลต",   85.00},
    {"น้ำเปล่า",        15.00},
};
```

สูงสุด `UI_MENU_MAX_ITEMS` (24) รายการ เกิน 9 รายการตารางจะเลื่อนดูได้

### เรื่องภาษี

ค่าเริ่มต้นตั้งเป็น **ราคารวมภาษีแล้ว** (`vatIncluded = true`) ตามธรรมเนียมร้านค้าปลีกไทย —
เมนูเขียน ฿65 ลูกค้าจ่าย ฿65 ในใบเสร็จจะแสดงภาษีที่ถอดออกมาพร้อมกำกับว่า "(รวมในราคาแล้ว)"

| ต้องการ | ตั้งค่าใน `kMenuConfig` |
|---|---|
| ราคารวมภาษีแล้ว | `vatRate = 0.07`, `vatIncluded = true` |
| คิดภาษีเพิ่มจากราคาป้าย | `vatRate = 0.07`, `vatIncluded = false` |
| ไม่แสดงภาษีเลย | `vatRate = 0` (แถวภาษีจะถูกซ่อนอัตโนมัติ) |

---

## ทดสอบโดยไม่ต้องโอนเงินจริง

ดูยอดบนจอก่อน (เช่น `215.37`) แล้วยิงข้อความเข้า topic จริง:

```bash
mosquitto_pub -h <broker> -p 1883 -u <user> -P '<pass>' \
  -t payment/scb -q 1 \
  -m '{"id":"test-001","amount":215.37,"amountText":"215.37","uid":1,"source":"manual-test"}'
```

- `amount` ต้องตรงกับยอดบนจอ **ทุกสตางค์** ไม่งั้นจะขึ้นแถบเตือนสีเหลืองแทน
- `id` ต้องเปลี่ยนทุกครั้งที่ทดสอบ ไม่งั้นโดนตัวกันซ้ำกรอง

---

## โครงสร้างโปรเจกต์

```
├── platformio.ini              ตั้งค่า build, ไลบรารี, platform
├── boards/
│   └── waveshare_...43b.json   นิยามบอร์ด (16MB flash, octal PSRAM)
├── tools/
│   └── gen_fonts.ps1           สคริปต์สร้างฟอนต์ไทย
└── src/
    ├── main.cpp                เมนูสินค้า + เชื่อมทุกส่วนเข้าด้วยกัน
    ├── ui/
    │   ├── ui_theme.h          สี ระยะ รัศมีมุม — แก้ที่เดียวเปลี่ยนทั้งแอป
    │   ├── ui_menu.cpp/.h      หน้าเลือกสินค้า + ตะกร้า
    │   └── ui_payment.cpp/.h   หน้า QR + นับถอยหลัง + กล่องยืนยัน + หน้าสำเร็จ
    ├── pay/
    │   └── promptpay.cpp/.h    สร้าง payload EMVCo + CRC-16/CCITT
    ├── net/
    │   ├── app_config.h        ⚙️ ค่าตั้งทั้งหมด (gitignored)
    │   └── payment_client.cpp  WiFi + MQTT + กันนับซ้ำ
    ├── fonts/                  ฟอนต์ไทยที่แปลงเป็นบิตแมปแล้ว
    ├── lv_conf.h               ตั้งค่า LVGL
    └── lvgl_v8_port.cpp/.h     ตัวเชื่อม LVGL↔จอ (ของ Espressif ไม่ต้องแก้)
```

**การใช้หน่วยความจำ:** Flash ~22% (1.47 MB จาก 6.5 MB) · RAM ~16% (53 KB จาก 320 KB)

---

## แก้ปัญหาที่พบบ่อย

<details>
<summary><b>จอค่อย ๆ ไล่ขึ้นทีละแถบจากบนลงล่าง</b></summary>

LVGL v8 เบลอเงาด้วยซอฟต์แวร์ ต้นทุนโตตามความกว้างเงา และเมื่อวาดแบบแบ่งแถบ
เงาหนึ่งวงจะถูกคำนวณใหม่ทุกแถบที่มันพาดผ่าน

- คุมให้ `shadow_width + radius` ไม่เกิน `LV_SHADOW_CACHE_SIZE` (ตั้งไว้ 64) เงาจะถูกแคช
- เร่งเพิ่มได้ด้วยการเพิ่ม `LVGL_PORT_BUFFER_SIZE_HEIGHT` ใน `src/lvgl_v8_port.h` จาก 20 เป็น 40
</details>

<details>
<summary><b>ภาพฉีก (tearing) ตอนเล่นแอนิเมชัน</b></summary>

แก้ `LVGL_PORT_AVOID_TEARING_MODE` ใน [`src/lvgl_v8_port.h`](src/lvgl_v8_port.h) จาก `0` เป็น `3`
(double buffer + direct mode) โค้ดใน `main.cpp` รองรับไว้แล้ว

ค่าเริ่มต้นเป็น `0` ตามที่ Espressif แนะนำสำหรับ Arduino เพราะปลอดภัยกว่า
โหมด 3 ลื่นกว่าแต่กินแบนด์วิดท์ PSRAM มากขึ้น
</details>

<details>
<summary><b><code>ld: reopening ... .o: No such file or directory</code></b></summary>

มี build สองตัวเขียนลง `.pio/build/` พร้อมกัน (เช่นสั่ง `pio run` ค้างไว้แล้วกด upload ใน IDE ซ้ำ)
ตัวหนึ่งลบ `.o` เพื่อเขียนทับ อีกตัวกำลัง link พอดี

**แก้:** รอให้ตัวเดิมจบแล้วสั่งใหม่ ไม่ต้อง clean
</details>

<details>
<summary><b>อัปโหลดเสร็จแล้วขึ้น <code>OSError(22, ...)</code> / pySerial error</b></summary>

**อัปโหลดสำเร็จแล้ว** ให้ดูบรรทัด `Hash of data verified.` เป็นหลัก

บอร์ดนี้ใช้ USB ในตัวชิป (native CDC) พอ hard reset เสร็จ ชิปจะตัดการเชื่อมต่อ USB
แล้ว enumerate ใหม่ พอร์ตเดิมจึงหายไปกลางคัน เป็นพฤติกรรมปกติ ไม่ต้องแก้
(พอร์ต COM อาจเปลี่ยนเลขหลังรีเซ็ต)
</details>

<details>
<summary><b>ชิปสถานะค้างที่ "ตัวอ่านเมลออฟไลน์"</b></summary>

ตู้ต่อ broker ได้แล้ว แต่ยังไม่เห็นสถานะ `online` จาก topic `payment/status`

- ตรวจว่า `main.js` ฝั่ง [PromptPay-Mail-To-MQTT](https://github.com/watggwp/PromptPay-Mail-To-MQTT) รันอยู่จริง
- ตรวจว่า `MQTT_STATUS_TOPIC` ตรงกันทั้งสองฝั่ง
- สถานะนี้เป็น retained message ตู้จะได้ทันทีที่ subscribe ถ้าไม่ได้แปลว่ายังไม่เคยมีใคร publish
</details>

<details>
<summary><b>QR สแกนไม่ได้ / แอปธนาคารไม่รู้จัก</b></summary>

ตรวจ `PROMPTPAY_ID` ใน `app_config.h` — รองรับเบอร์มือถือ 10 หลัก, เลขบัตรประชาชน/นิติบุคคล 13 หลัก
และ e-Wallet 15 หลัก ถ้ารูปแบบผิด จอจะขึ้นข้อความ "เลขพร้อมเพย์ไม่ถูกต้อง" แทน QR

payload เต็มถูกพิมพ์ออก Serial log ทุกครั้งที่สร้าง QR เอาไปตรวจกับเครื่องมืออื่นได้
</details>

---

## ข้อควรระวังด้านความปลอดภัย

- `src/net/app_config.h` เก็บรหัส WiFi และ MQTT เป็นข้อความธรรมดา — ถูก gitignore ไว้แล้ว **อย่า commit**
- การเชื่อมต่อ MQTT ค่าเริ่มต้นเป็น `mqtt://` (ไม่เข้ารหัส) ถ้าวิ่งข้ามอินเทอร์เน็ตควรเปลี่ยนเป็น `mqtts://` port 8883
- ระบบยืนยันการชำระจาก**เมล**เท่านั้น ไม่ได้เช็คกับ API ธนาคาร ถ้ามีใครปลอมเมลเข้ากล่องได้
  หรือเข้าถึง broker ได้ ก็สั่งให้ตู้คิดว่าได้เงินแล้วได้ — ควรจำกัดสิทธิ์ทั้งกล่องเมลและ broker ให้รัดกุม

---

## เครดิต

| | |
|---|---|
| หลังบ้าน | **[watggwp/PromptPay-Mail-To-MQTT](https://github.com/watggwp/PromptPay-Mail-To-MQTT)** |
| ฟอนต์ | [Sarabun](https://github.com/cadsondemak/Sarabun) โดย Cadson Demak (SIL OFL 1.1) |
| ไดรเวอร์จอ | [ESP32_Display_Panel](https://github.com/esp-arduino-libs/ESP32_Display_Panel) โดย Espressif |
| GUI | [LVGL](https://lvgl.io/) |
| มาตรฐาน QR | [EMVCo QR Code Specification](https://www.emvco.com/emv-technologies/qr-codes/) / Thai QR Payment |
