# 模組 10 — 延伸:framebuffer、SMP、網路(擇一深入)

> **本模組地圖**:核心已完整。這裡是「把觸角伸出去」的延伸單元,三選一深入即可。我們**重點做 framebuffer**,因為它能兌現整門課的一個承諾:當初「先不做 GUI 但預留通用接口」,現在只要**實作那個介面**,圖形輸出就接上了 —— 你的抽象設計是對的。另外簡述 SMP 與網路,當作進階方向。
>
> 上承:[模組 9 — 整合 Shell](./09-shell.md)。下接:[模組 11 — Contributor 工作流](./11-contributor.md)。

---

## 1. 學習目標(擇一達成)

- **framebuffer(建議)**:用 mailbox 取得一塊畫面緩衝區,畫像素、畫文字;把它實作成 `char_device`,讓 `kprintf` 不改一行就能印到螢幕。
- **SMP**:喚醒其他三個 CPU 核心,讓它們也參與排程。
- **網路**:認識最簡單的乙太網/封包收發概念與方向。

---

## 2. 為什麼 framebuffer 是「抽象設計的兌現」

回想:
- 模組 2 你設計了 `struct char_device`,UART 是第一個實作,並**預留了 `display.h` 空介面**。
- 當時說:「未來 framebuffer console 也實作同一介面,`kprintf` 完全不用改。」

現在來證明這句話。做完 framebuffer console 後,你只需要:
```c
console_set(fb_console);   /* 把主控台從 UART 換成螢幕 */
```
`kprintf` 一行都不改,輸出就從序列埠變到 HDMI 螢幕上。**這就是介面抽象的回報 —— 幾個月前的設計決策,現在讓你幾乎零成本接上全新的輸出裝置。** GUI 要往上疊,也是疊在這層之上。

---

## 3. 核心概念:mailbox 與 framebuffer

樹莓派的畫面緩衝區由 **GPU** 管理。CPU 透過 **mailbox**(一個 CPU↔GPU 的訊息通道)向 GPU 要一塊 framebuffer:告訴它「我要 1024×768、每像素 32 bit」,GPU 配好後回一個記憶體位址,CPU 往那塊記憶體寫像素,畫面就顯示出來。

```
 CPU ──"我要 1024x768x32 的畫面"──► mailbox ──► GPU
 CPU ◄──"好了,緩衝區在位址 0x......、每行 pitch bytes"── GPU
 CPU 往那塊記憶體寫 RGBA 像素 → 螢幕顯示
```

---

## 4. 動手做:framebuffer

`include/framebuffer.h`:
```c
#ifndef _FRAMEBUFFER_H
#define _FRAMEBUFFER_H
#include "types.h"
#include "char_device.h"

struct framebuffer {
        uint32_t *ptr;                   /* GPU 給的畫面記憶體 */
        uint32_t width, height;          /* 像素 */
        uint32_t pitch;                  /* 每一列佔幾 bytes(可能大於 width*4) */
};

int fb_init(struct framebuffer *fb);     /* drivers/mailbox.c:向 GPU 要一塊 framebuffer */
struct char_device *fbcon_init(void);    /* drivers/fbcon.c:把螢幕包成 char_device */

#endif
```

`drivers/mailbox.c`(向 GPU 要一塊 framebuffer):
```c
#include "types.h"
#include "mmio.h"
#include "framebuffer.h"

#define MBOX_BASE   (PBASE + 0xB880)
#define MBOX_READ   (MBOX_BASE + 0x00)
#define MBOX_STATUS (MBOX_BASE + 0x18)
#define MBOX_WRITE  (MBOX_BASE + 0x20)
#define MBOX_FULL   0x80000000
#define MBOX_EMPTY  0x40000000

/* 16-byte 對齊的訊息緩衝區 */
static volatile uint32_t __attribute__((aligned(16))) mbox[36];

static int mbox_call(uint8_t ch)
{
        uint32_t addr = ((uint32_t)(uintptr_t)mbox & ~0xF) | (ch & 0xF);
        while (mmio_read(MBOX_STATUS) & MBOX_FULL) ;
        mmio_write(MBOX_WRITE, addr);
        while (1) {
                while (mmio_read(MBOX_STATUS) & MBOX_EMPTY) ;
                if (mmio_read(MBOX_READ) == addr)
                        return mbox[1] == 0x80000000;   /* 回應成功碼 */
        }
}


int fb_init(struct framebuffer *fb)
{
        int i = 0;
        mbox[i++] = 0;              /* size,稍後填 */
        mbox[i++] = 0;              /* request */
        mbox[i++] = 0x48003; mbox[i++] = 8; mbox[i++] = 8; mbox[i++] = 1024; mbox[i++] = 768; /* set phys w/h */
        mbox[i++] = 0x48004; mbox[i++] = 8; mbox[i++] = 8; mbox[i++] = 1024; mbox[i++] = 768; /* set virt w/h */
        mbox[i++] = 0x48005; mbox[i++] = 4; mbox[i++] = 4; mbox[i++] = 32;                     /* set depth */
        mbox[i++] = 0x40001; mbox[i++] = 8; mbox[i++] = 8; mbox[i++] = 4096; mbox[i++] = 0;    /* alloc fb → 回位址,pitch */
        mbox[i++] = 0x40008; mbox[i++] = 4; mbox[i++] = 4; mbox[i++] = 0;                      /* get pitch */
        mbox[i++] = 0;             /* end tag */
        mbox[0] = i * 4;

        if (!mbox_call(8))
                return -1;
        fb->ptr    = (uint32_t *)(uintptr_t)(mbox[19] & 0x3FFFFFFF);   /* fb 位址(去掉 GPU 別名) */
        fb->pitch  = mbox[24];
        fb->width  = 1024;
        fb->height = 768;
        return 0;
}
```

> mailbox 訊息裡每個 tag 的格式是「tag 編號、值的大小、請求/回應碼、值…」。照上面的排法,GPU 回填的 framebuffer 位址在 `mbox[19]`、pitch 在 `mbox[24]`,自己數一次就懂了。
>
> 我們目前**沒開資料快取**(模組 7),所以 CPU 寫進 `mbox[]` 的內容 GPU 一定看得到。日後開了快取,送出前要先把這塊 clean 到記憶體,否則 GPU 讀到的是舊資料。

### 點陣字型

畫字需要一張「每個字元長什麼樣子」的點陣字型。我們用 [dhepper/font8x8](https://github.com/dhepper/font8x8) 的 `font8x8_basic`(Public Domain):128 個 ASCII 字元,每個 8 bytes、一個 byte 一列,**最低位元是最左邊的像素**。參考實作把它放在 `drivers/font8x8.c`,宣告成 `const uint8_t font8x8[128][8]`。

---

## 5. 動手做:把 framebuffer 包成 `char_device`(兌現時刻)

現在關鍵一步:讓 framebuffer console **實作模組 2 的 `char_device` 介面**,維護游標位置、處理換行與捲動。

`drivers/fbcon.c`:
```c
#include "framebuffer.h"

extern const uint8_t font8x8[128][8];   /* drivers/font8x8.c */

#define FG 0xFFFFFFFF                   /* 白字 */
#define BG 0x00000000                   /* 黑底 */

static struct framebuffer fb;
static int cur_x, cur_y;                /* 游標位置,以「字元格」為單位 */
static int cols, rows;                  /* 一個畫面幾欄、幾列字 */

static void fb_pixel(int x, int y, uint32_t rgba)
{
        uint32_t *p = (uint32_t *)((uint8_t *)fb.ptr + y * fb.pitch) + x;
        *p = rgba;
}

static void fb_char(int cx, int cy, char c, uint32_t fg)
{
        const uint8_t *g = font8x8[(int)c & 0x7F];
        for (int row = 0; row < 8; row++)
                for (int col = 0; col < 8; col++)
                        fb_pixel(cx * 8 + col, cy * 8 + row,
                                 (g[row] & (1 << col)) ? fg : BG);   /* 背景也畫,覆蓋掉舊字 */
}

/* 整個畫面往上捲一列字(8 像素),最後一列清空 */
static void fb_scroll(void)
{
        uint32_t words = fb.pitch / 4;
        uint32_t *dst = fb.ptr;
        uint32_t *src = fb.ptr + 8 * words;
        for (uint32_t i = 0; i < (fb.height - 8) * words; i++)
                dst[i] = src[i];
        for (uint32_t i = (fb.height - 8) * words; i < fb.height * words; i++)
                dst[i] = BG;
}

static int fbcon_putc(struct char_device *dev, char c)
{
        (void)dev;
        if (c == '\n') {
                cur_x = 0;
                cur_y++;
        } else if (c == '\b') {
                if (cur_x > 0)
                        cur_x--;
        } else if (c != '\r') {
                fb_char(cur_x, cur_y, c, FG);
                cur_x++;
        }
        if (cur_x >= cols) {
                cur_x = 0;
                cur_y++;
        }
        if (cur_y >= rows) {                    /* 超出畫面:捲動,而不是寫到 framebuffer 外面 */
                fb_scroll();
                cur_y = rows - 1;
        }
        return 0;
}

/* 螢幕沒有鍵盤輸入,getc 一律回傳 -1(不能是 NULL:有人呼叫就會跳到位址 0) */
static int fbcon_getc(struct char_device *dev)
{
        (void)dev;
        return -1;
}

static struct char_device fbcon = { .putc = fbcon_putc, .getc = fbcon_getc };

struct char_device *fbcon_init(void)
{
        if (fb_init(&fb) < 0)
                return NULL;
        cols = fb.width / 8;
        rows = fb.height / 8;
        return &fbcon;
}
```

和舊版骨架相比,有三個非做不可的地方:

1. **捲動**:1024×768 的畫面只有 96 列字。沒捲動的話,第 97 列起會寫到 framebuffer **後面**那塊不屬於你的記憶體(QEMU 上看不出異狀,真機上可能蓋掉 GPU 的資料)。
2. **背景也要畫**:只畫「亮」的像素,捲動或退格後舊字會殘留。
3. **`getc` 不能是 NULL**:shell 會呼叫 `console->getc`,NULL 就是跳到位址 0。螢幕沒有輸入,回傳 -1 即可。

在 `kmain` 掛載完檔案系統之後:
```c
        /* 模組 10:把主控台換成螢幕。kprintf 一行都不用改 */
        struct char_device *screen = fbcon_init();
        if (!screen) {
                kprintf("fbcon: mailbox call failed\n");
        } else {
                kprintf("fbcon: switching console to framebuffer\n");
                console_set(screen);                      /* ← 就這一行 */
                for (int i = 1; i <= 100; i++)            /* 超過一個畫面(96 列),順便測捲動 */
                        kprintf("scroll test line %d\n", i);
                kprintf("Hello, HDMI! rendered by MY framebuffer console.\n");
                kprintf("kprintf did not change at all.\n");
                console_set(uart);                        /* 再一行換回 UART,shell 繼續用序列埠 */
                kprintf("fbcon: back to UART\n");
        }

```

Makefile 的 `SRCS_C` 加上 `drivers/mailbox.c drivers/fbcon.c drivers/font8x8.c`。

> **停下來體會**:`kprintf`、shell、所有用 `console` 的程式碼,**一行都沒改**,輸出就從 UART 換到了螢幕;再一行又換回來。這就是模組 2 那個 `struct char_device` 設計的全部意義。GUI(視窗、按鈕)只是在這層 framebuffer 之上再疊抽象 —— 地基你已經打好了。

### 怎麼看到畫面

- **QEMU 視窗**:`make run-gui`(就是拿掉 `-display none`)。
- **自動驗證**:`make test` 會用 `tools/qemu-screendump.sh` 透過 QEMU monitor 的 `screendump` 擷取畫面,再由 `tools/fb-check.py` 依 `font8x8.c` 逐像素比對最後幾列是不是正確的文字。
- **真機**:接 HDMI。

---

## 6. 延伸方向二:SMP(多核心)

樹莓派有 4 核,你目前只用 core 0(模組 1 讓其他核心 halt)。SMP 的方向:
- 其他核心開機時停在一個「spin table」等待(讀一個約定的記憶體位址,非 0 就跳過去)。
- core 0 把各核心的進入點寫進 spin table,喚醒它們,各自設堆疊、開 MMU、加入排程。
- **新問題**:run queue、記憶體配置器現在被多核心同時存取 —— 模組 6 的 spinlock 終於派上真正用場(不再只是單核關中斷)。這會讓你真正理解「為什麼需要 SMP-safe 的鎖」。

---

## 7. 延伸方向三:網路(概念)

方向:樹莓派 3 的乙太網掛在 USB 上(較複雜);較簡單的教學路徑是先在 QEMU 用一個簡化網卡,實作:
- 收發乙太網訊框(frame)。
- 手寫最小 ARP、IP、UDP,能收發一個 UDP 封包。
- 這會用到你熟悉的模式:網路裝置也是一個「實作某介面的驅動」(對映 Linux `struct net_device`)。

---

## 8. 驗收里程碑(依你選的方向)

- **framebuffer**:螢幕(或 QEMU 視窗)顯示由你的 framebuffer console 渲染的文字;`console_set` 一行切換 UART↔螢幕。**核心價值:證明介面抽象讓新輸出裝置零成本接入。** 參考實作的畫面最後三列是:
  ```
  scroll test line 100
  Hello, HDMI! rendered by MY framebuffer console.
  kprintf did not change at all.
  ```
  (前面的 `scroll test line 8` ~ `99` 是捲動後留在畫面上的。)序列埠則看到 `fbcon: switching console to framebuffer`、`fbcon: back to UART`,之後 shell 照常可用。
- **SMP**:`ps` 顯示 task 分布在多個核心;壓力測試靠 spinlock 保護不崩。
- **網路**:能在 QEMU 收發一個 UDP 封包。

---

## 9. 對映 Linux

| 你的延伸 | Linux 對應 |
|---|---|
| framebuffer + fbcon | `drivers/video/fbdev/`、`drivers/gpu/drm/`、fbcon |
| `char_device` → 螢幕 | Linux console / tty 子系統 |
| SMP spin table | `arch/arm64/kernel/smp_spin_table.c` |
| 網路裝置 | `struct net_device`、`net/` |

**去看看**:`drivers/gpu/drm/`(現代 Linux 的圖形基礎 DRM/KMS)、`arch/arm64/kernel/smp.c`。你會發現 GUI 這件事在 Linux 也是層層抽象疊上去的,而最底層和你做的 framebuffer 是同一件事。

---

## 10. 作業

### 作業 10-1(必做,擇一方向):完成延伸
選 framebuffer / SMP / 網路其一,達成第 8 節對應里程碑。
**驗收**:里程碑達成;寫下「這個延伸用到了前面哪些模組」。

### 作業 10-2(framebuffer 方向):同時輸出 + 彩色
(捲動已在第 5 節完成。)寫一個新的 `char_device`「tee」:`putc` 同時呼叫 UART 和 fbcon 的 `putc`,`getc` 交給 UART,讓 shell 的輸出同時出現在序列埠與螢幕上。再讓 `kprintf` 支援簡單顏色(如錯誤訊息紅色)。
**驗收**:`console_set(tee)` 後在序列埠打的 shell 指令,螢幕上也看得到;錯誤訊息變色。

### 作業 10-3(SMP 方向):多核排程
喚醒至少 1 個額外核心,兩核心共用 run queue(spinlock 保護)跑 task。
**驗收**:壓力測試下 counter 正確(spinlock 生效)、無隨機崩潰。

### 作業 10-4(反思,必做):抽象回顧
寫 300 字:這學期哪些「當初多花力氣定義的介面」在後面省了你的事?舉 `char_device`、`block_device`、`irq_chip`、`file_ops` 至少兩例。
**驗收**:能具體說出介面帶來的可抽換性。

---

## 11. 本模組檢查清單

- [ ] 擇一方向並達成里程碑
- [ ] (framebuffer)親眼驗證 `console_set` 一行切換輸出裝置
- [ ] 理解 GUI 是疊在 framebuffer/char_device 之上的更高抽象
- [ ] 完成作業 10-4,能反思介面設計的價值
- [ ] 看過 Linux 對應子系統(DRM / smp / net)

做完以上,前往 **[模組 11 — Contributor 工作流](./11-contributor.md)**。最後一站:把「讀懂 kernel」變成「能貢獻」—— 學會讀大型原始碼的方法、Git 與 patch 流程、找到你的第一個貢獻點,並淺嚐 Rust for Linux。你的畢業成就是**交出一個真實的 patch/PR**。
