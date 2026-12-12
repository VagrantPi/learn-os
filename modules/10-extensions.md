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

`drivers/mailbox.c`(取得 framebuffer,節錄):
```c
#include "types.h"
#include "mmio.h"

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

struct framebuffer { uint32_t *ptr; uint32_t width, height, pitch; };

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

畫一個像素、清畫面:
```c
static void fb_pixel(struct framebuffer *fb, int x, int y, uint32_t rgba)
{
        uint32_t *p = (uint32_t *)((uint8_t *)fb->ptr + y * fb->pitch) + x;
        *p = rgba;
}
```

畫字元(用一張 8×8 點陣字型,每個字元 8 bytes,每 bit 一個像素):
```c
extern const uint8_t font8x8[128][8];   /* 一張現成點陣字型 */

static void fb_char(struct framebuffer *fb, int cx, int cy, char c, uint32_t fg)
{
        const uint8_t *g = font8x8[(int)c];
        for (int row = 0; row < 8; row++)
                for (int col = 0; col < 8; col++)
                        if (g[row] & (1 << col))
                                fb_pixel(fb, cx * 8 + col, cy * 8 + row, fg);
}
```

---

## 5. 動手做:把 framebuffer 包成 `char_device`(兌現時刻)

現在關鍵一步:讓 framebuffer console **實作模組 2 的 `char_device` 介面**,維護游標位置、處理換行與捲動。

```c
static struct framebuffer fb;
static int cur_x, cur_y;

static int fbcon_putc(struct char_device *dev, char c)
{
        (void)dev;
        if (c == '\n') { cur_x = 0; cur_y++; }
        else { fb_char(&fb, cur_x, cur_y, c, 0xFFFFFFFF); cur_x++; }
        if (cur_x >= 128) { cur_x = 0; cur_y++; }
        /* cur_y 超出畫面時捲動(作業補) */
        return 0;
}

static struct char_device fbcon = { .putc = fbcon_putc, .getc = NULL };

struct char_device *fbcon_init(void)
{
        fb_init(&fb);
        return &fbcon;
}
```

在 `kmain`:
```c
struct char_device *screen = fbcon_init();
console_set(screen);          /* ← 就這一行,kprintf 從此印到螢幕 */
kprintf("Hello, HDMI! rendered by MY framebuffer console.\n");
```

> **停下來體會**:`kprintf`、shell、所有用 `console` 的程式碼,**一行都沒改**,輸出就從 UART 換到了螢幕。這就是模組 2 那個 `struct char_device` 設計的全部意義。GUI(視窗、按鈕)只是在這層 framebuffer 之上再疊抽象 —— 地基你已經打好了。
>
> QEMU 需加 `-serial stdio` 之外開圖形視窗(預設 raspi3b 會有顯示輸出);真機接 HDMI 就能看到。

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

- **framebuffer**:螢幕(或 QEMU 視窗)顯示由你的 framebuffer console 渲染的文字;`console_set` 一行切換 UART↔螢幕。**核心價值:證明介面抽象讓新輸出裝置零成本接入。**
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

### 作業 10-2(framebuffer 方向):捲動 + 彩色
支援畫面寫滿時上捲一行,並讓 `kprintf` 支援簡單顏色(如錯誤訊息紅色)。
**驗收**:長輸出能捲動;錯誤訊息變色。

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
