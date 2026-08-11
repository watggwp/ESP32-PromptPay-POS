# =============================================================================
#  gen_fonts.ps1 - สร้างฟอนต์ไทย (Sarabun) สำหรับ LVGL v8
# =============================================================================
#  ต้องมี Node.js ติดตั้งอยู่ (ใช้ npx เรียก lv_font_conv โดยไม่ต้อง install ถาวร)
#
#  วิธีใช้:   powershell -ExecutionPolicy Bypass -File tools\gen_fonts.ps1
#
#  ฟอนต์ที่ได้จะถูกเขียนลง src\fonts\*.c  และประกาศไว้ใน src\fonts\ui_fonts.h
#  ทุกฟอนต์ผนวกสัญลักษณ์ FontAwesome ของ LVGL เข้าไปด้วย จึงใช้ LV_SYMBOL_*
#  ปนกับข้อความไทยใน label เดียวกันได้เลย
# =============================================================================

$ErrorActionPreference = 'Stop'
$root    = Split-Path -Parent $PSScriptRoot
$ttfDir  = Join-Path $PSScriptRoot 'ttf'
$outDir  = Join-Path $root 'src\fonts'

New-Item -ItemType Directory -Force -Path $ttfDir, $outDir | Out-Null

# --- 1. ดาวน์โหลดไฟล์ต้นฉบับถ้ายังไม่มี -------------------------------------
$sources = @{
    'Sarabun-Regular.ttf'  = 'https://github.com/google/fonts/raw/main/ofl/sarabun/Sarabun-Regular.ttf'
    'Sarabun-SemiBold.ttf' = 'https://github.com/google/fonts/raw/main/ofl/sarabun/Sarabun-SemiBold.ttf'
    'Sarabun-Bold.ttf'     = 'https://github.com/google/fonts/raw/main/ofl/sarabun/Sarabun-Bold.ttf'
    'FontAwesome5.woff'    = 'https://github.com/lvgl/lvgl/raw/release/v8.4/scripts/built_in_font/FontAwesome5-Solid%2BBrands%2BRegular.woff'
}
foreach ($name in $sources.Keys) {
    $dest = Join-Path $ttfDir $name
    if (-not (Test-Path $dest)) {
        Write-Host "ดาวน์โหลด $name ..."
        Invoke-WebRequest -Uri $sources[$name] -OutFile $dest
    }
}

# --- 2. ชุดอักขระ -----------------------------------------------------------
# ไทยเต็มช่วง U+0E00-U+0E7F (รวม ฿ ที่ U+0E3F) + ASCII + สัญลักษณ์ LVGL
$thaiRanges  = @('0x20-0x7F', '0x0E00-0x0E7F')

# สัญลักษณ์ LVGL ที่ UI ใช้ - เพิ่มได้ตามต้องการ ดูรหัสได้ใน lvgl/src/font/lv_symbol_def.h
$symbols = @(
    '0xF00C',  # LV_SYMBOL_OK
    '0xF00D',  # LV_SYMBOL_CLOSE
    '0xF053',  # LV_SYMBOL_LEFT
    '0xF054',  # LV_SYMBOL_RIGHT
    '0xF021',  # LV_SYMBOL_REFRESH
    '0xF1EB',  # LV_SYMBOL_WIFI
    '0xF071',  # LV_SYMBOL_WARNING
    '0xF0C5',  # LV_SYMBOL_COPY
    '0xF015',  # LV_SYMBOL_HOME
    '0xF013',  # LV_SYMBOL_SETTINGS
    '0xF0E7',  # LV_SYMBOL_CHARGE
    '0xF240'   # LV_SYMBOL_BATTERY_FULL
)

# เฉพาะตัวเลข/เครื่องหมายสกุลเงิน สำหรับฟอนต์ยอดเงินตัวใหญ่ (ประหยัดแฟลชมาก)
$numRanges = @('0x20', '0x2C-0x2E', '0x30-0x39', '0x0E3F')

# --- 3. รายการฟอนต์ที่จะสร้าง ----------------------------------------------
$fonts = @(
    @{ Name = 'font_th_16'; Face = 'Sarabun-Regular.ttf';  Size = 16; Ranges = $thaiRanges; Symbols = $symbols }
    @{ Name = 'font_th_20'; Face = 'Sarabun-Regular.ttf';  Size = 20; Ranges = $thaiRanges; Symbols = $symbols }
    @{ Name = 'font_th_26'; Face = 'Sarabun-SemiBold.ttf'; Size = 26; Ranges = $thaiRanges; Symbols = $symbols }
    @{ Name = 'font_th_34'; Face = 'Sarabun-Bold.ttf';     Size = 34; Ranges = $thaiRanges; Symbols = $symbols }
    @{ Name = 'font_num_64'; Face = 'Sarabun-Bold.ttf';    Size = 64; Ranges = $numRanges;  Symbols = @() }
)

# --- 4. แปลง ---------------------------------------------------------------
foreach ($f in $fonts) {
    $out  = Join-Path $outDir "$($f.Name).c"
    $args = @('--yes', 'lv_font_conv@latest', '--font', (Join-Path $ttfDir $f.Face))
    foreach ($r in $f.Ranges) { $args += @('-r', $r) }
    if ($f.Symbols.Count -gt 0) {
        $args += @('--font', (Join-Path $ttfDir 'FontAwesome5.woff'))
        foreach ($s in $f.Symbols) { $args += @('-r', $s) }
    }
    $args += @(
        '--size', $f.Size, '--bpp', '4', '--no-compress',
        '--format', 'lvgl', '--lv-include', 'lvgl.h',
        '--force-fast-kern-format', '-o', $out
    )

    Write-Host "สร้าง $($f.Name) ($($f.Face) @ $($f.Size)px) ..."
    & npx @args
    if ($LASTEXITCODE -ne 0) { throw "lv_font_conv ล้มเหลวที่ $($f.Name)" }

    $kb = [math]::Round((Get-Item $out).Length / 1KB, 1)
    Write-Host "  -> $out ($kb KB)" -ForegroundColor Green
}

Write-Host ""
Write-Host "เสร็จแล้ว ฟอนต์ทั้งหมดอยู่ที่ $outDir" -ForegroundColor Green
Write-Host "อย่าลืม: ถ้าเพิ่ม/ลบฟอนต์ ต้องแก้ LV_FONT_CUSTOM_DECLARE ใน src\lv_conf.h ด้วย"
