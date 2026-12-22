# 模組 11 — Contributor 工作流 + Rust for Linux 淺嚐

> **本模組地圖**:你已經懂 OS、看得懂 kernel 的骨架。最後一哩路,是把「看得懂」變成「能貢獻」。這裡不寫自己的 OS,而是教一套**可訓練的技能**:如何讀大型原始碼、如何用 Git 與 patch 流程交出修改、如何找到你的第一個貢獻點。最後淺嚐 Rust for Linux。**畢業成就:交出一個真實的 patch 或 PR。**
>
> 上承:[模組 10 — 延伸](./10-extensions.md)。全課終點。

---

## 1. 學習目標

做完這個模組,你會:

- 有一套**讀大型陌生原始碼**的方法(交叉索引、追呼叫鏈、看歷史)。
- 熟悉 **Git 貢獻流程**:branch、commit message、rebase、拆 patch。
- 認得**兩種主流貢獻流程**:Linux 的 mailing list(`git send-email` + `checkpatch.pl`)與一般專案的 GitHub/GitLab PR。
- 知道**如何找到適合新手的第一個貢獻點**。
- 淺嚐 **Rust for Linux**:用 Rust 寫一個最小核心模組。
- 完成畢業成就:送出一個真實的 patch/PR。

---

## 2. 先備知識

前面所有模組(尤其模組 6 里程碑 Y 寫過的 LKM),以及一台裝好 Git 的機器。

---

## 3. 技能一:讀懂一份你沒寫過的大型原始碼

Linux 有三千多萬行。沒人「讀完」它 —— 高手都是**用工具快速定位**、只讀相關的一小塊。這是可訓練的技能:

### 工具箱
- **[Bootlin Elixir](https://elixir.bootlin.com/linux/latest/source)**:線上 Linux 交叉索引。點任何符號(函式、struct)直接跳到定義與所有使用處。**讀 kernel 最重要的工具**,這學期你已用它對照過很多次。
- **本地 `ctags` / `cscope`**:在自己 clone 的 kernel 裡建索引,編輯器內跳定義、找呼叫者。
  ```bash
  # 在 kernel 原始碼根目錄
  make cscope       # 產生 cscope 資料庫
  make tags         # 產生 ctags
  ```
- **`git log` / `git blame`**:看一段程式碼**為什麼**變成這樣、誰在哪個 commit 改的、commit 訊息怎麼解釋。
  ```bash
  git log --oneline drivers/tty/serial/amba-pl011.c   # 這個檔的修改史(PL011 驅動的檔名是 amba-pl011.c)
  git blame -L 100,120 <file>                     # 這 20 行各是誰、哪個 commit
  ```
- **`Documentation/`**:kernel 自帶大量說明文件。碰到子系統先讀它的 doc。

### 追一條呼叫鏈的練習(把這學期的知識收束)
用 Elixir 從 `write()` 一路追到 UART 驅動,對照你自己做過的每一層:
```
sys_write (fs/read_write.c)          ← 你的 sys_write(模組 7)
  → vfs_write (fs/read_write.c)      ← 你的 vfs(模組 8)
    → tty_write / ...                ← 你的 char_device(模組 2)
      → pl011 driver 送字元          ← 你的 uart_send(模組 2)!
                                       (drivers/tty/serial/amba-pl011.c)
```
**你這學期做的每一層,在真 Linux 都走過了。** 這條鏈你追得動,代表你真的「看得懂 Linux」了。

---

## 4. 技能二:Git 貢獻流程

### 好的 commit
- **一個 commit 做一件事**(邏輯上不可分割的最小改動)。
- **commit message 格式**(kernel 慣例):
  ```
  子系統: 一句話講「做了什麼」(祈使句,不超過 ~50 字)

  空一行後,詳述「為什麼」要這個改動、原本有什麼問題。
  這裡解釋動機與脈絡,不是重複 diff 內容。

  Signed-off-by: Your Name <you@example.com>
  ```
  `Signed-off-by`(用 `git commit -s` 自動加)是 kernel 要求的 DCO(Developer Certificate of Origin,開發者來源證明):你聲明自己有權以該授權提交這段程式碼。

### 分支與 rebase
```bash
git checkout -b fix-typo-in-pl011      # 每個貢獻開一個分支
# ...修改...
git commit -s
git fetch upstream && git rebase upstream/master   # 保持在最新基礎上
```

---

## 5. 技能三:兩種主流貢獻流程

因為你最終想貢獻的工具尚未確定,兩種都示範一次,日後不管落在哪都走得通。

### 流程 A:Linux kernel(mailing list + email patch)
Linux **不用 GitHub PR**,而是把 patch 寄到子系統的 mailing list:
```bash
# 1) 一定要先跑格式檢查(不過關直接被退)
./scripts/checkpatch.pl --strict <your.patch>

# 2) 把 commit 變成 email patch 檔
git format-patch -1        # 產生 0001-*.patch

# 3) 找出該寄給誰(維護者與 list)
./scripts/get_maintainer.pl <your.patch>

# 4) 用 git send-email 寄出(需先設定 SMTP)
git send-email --to=<maintainer> --cc=<list> 0001-*.patch
```
- `checkpatch.pl` 和 `get_maintainer.pl` 都要在**核心原始碼的根目錄**執行,否則會說 `Must be run from the top-level dir. of a kernel tree`。
- 之後在 list 上會收到 review 意見,依意見改、寄 v2、v3……

**先在本機演練一次(不會寄出任何東西)**:`tools/patch-demo.sh` 會稀疏 clone Linux(約 30MB)、在 `amba-pl011.c` 改一行註解、`commit -s`、`format-patch`、跑 `checkpatch.pl --strict` 與 `get_maintainer.pl`。實測輸出:
```
total: 0 errors, 0 warnings, 0 checks, 8 lines checked
... has no obvious style problems and is ready for submission.
Russell King <linux@armlinux.org.uk> (maintainer:ARM PRIMECELL UART PL010 AND PL011 DRIVERS)
Greg Kroah-Hartman <gregkh@linuxfoundation.org> (maintainer:TTY LAYER AND SERIAL DRIVERS)
...
linux-serial@vger.kernel.org (open list:TTY LAYER AND SERIAL DRIVERS)
```
如果 commit 沒加 `-s`、訊息只寫一句 `fixed stuff`,checkpatch 會直接擋下:
```
WARNING: Missing commit description - Add an appropriate one
ERROR: Missing Signed-off-by: line(s)
```
> 演練用的是假的作者 `student@example.com`。真的要送出時,請用你自己的名字與信箱,而且**先確認這個改動真的有價值**:只為了練習而寄給維護者的 patch 會浪費他們的時間。
- **禮儀**:回覆用純文字、引用時只留相關段落、態度謙和、耐心等 review。

### 流程 B:一般專案(GitHub/GitLab PR)
大多數工具(QEMU 部分、各種 userspace 工具、Rust 生態)走這個:
```bash
# fork → clone → 開分支 → 改 → push 到你的 fork → 在網站開 Pull Request
git push origin fix-typo-in-pl011
# 到 GitHub 開 PR,填寫「做了什麼、為什麼、怎麼測」
```
- 讀該專案的 `CONTRIBUTING.md`,遵守它的規範(commit 格式、測試要求、DCO/CLA)。

---

## 6. 技能四:找到你的第一個貢獻點

新手最大的門檻不是能力,是**不知道從哪開始**。策略(由易到難):

1. **文件修正**:`Documentation/` 的錯字、過時說明、範例修正。門檻最低,能先走完整個流程一次。
2. **`good first issue` 標籤**:GitHub 專案常有此標籤,維護者特意為新手保留。
3. **Staging 驅動**:Linux 的 `drivers/staging/` 是尚未成熟的驅動,常有 `checkpatch` 風格問題、`TODO` 清單,是 kernel 新手的傳統起點。
4. **你這學期碰過的東西**:你研究過 PL011 UART、FAT、中斷 —— 從你**已經懂**的子系統下手,審 review 意見時才跟得上。

> **黃金原則**:第一個貢獻,**求「走完整個流程」而非「改很難的東西」**。哪怕只是修一個錯字,只要你完整走過 fork/patch/review/合併,你就從「讀者」變成「貢獻者」了。之後難度自然往上加。

---

## 7. Rust for Linux 淺嚐(約 1 週)

Linux 現在支援用 **Rust** 寫部分核心程式(驅動等)。部分新工具更是純 Rust。這裡花約一週體會「同一個 kernel 介面,換成 Rust 長怎樣」,不深入 ownership/lifetime 的硬核。

用 Rust 重寫你模組 6 寫過的那個字元裝置/hello 模組,對照差異:

`examples/11-rust-hello/myos_rust_hello.rs`(Kbuild 只有一行 `obj-m := myos_rust_hello.o`):
```rust
// SPDX-License-Identifier: GPL-2.0

//! 一個最小的 Rust for Linux 核心模組(以 Linux 6.8 實測;較新版本見教材說明)。
use kernel::prelude::*;

module! {
    type: MyModule,
    name: "myos_rust_hello",
    author: "your name",
    description: "My first Rust kernel module",
    license: "GPL",
}

struct MyModule;

impl kernel::Module for MyModule {
    fn init(_module: &'static ThisModule) -> Result<Self> {
        pr_info!("myos-rust: loaded! (safer than C)\n");   // 對照 C 的 pr_info
        Ok(MyModule)
    }
}

impl Drop for MyModule {
    fn drop(&mut self) {
        pr_info!("myos-rust: unloaded.\n");                // 對照 C 的 module_exit
    }
}
```

### 怎麼編譯、怎麼跑

Rust 模組要求比 C 模組嚴格,實測踩到的三件事:

1. **核心要開 `CONFIG_RUST`**。Ubuntu 24.04 只有 **amd64** 的核心有開,並提供 `linux-lib-rust-$(uname -r)` 套件(arm64 沒有,所以樹莓派上的 Raspberry Pi OS 不能直接做)。
2. **rustc 必須是「建核心的那一份」**。Ubuntu 6.8 核心用 Ubuntu 自己編的 rustc 1.75.0 建置,要裝 Ubuntu 的 `rustc` 套件;就算用 rustup 裝官方的 1.75.0 也會失敗(`E0514: found crate core compiled by an incompatible version of rustc`)。
3. 檔案開頭要有 `//!` 的 crate 文件註解,否則核心的 `-W missing-docs` 會警告。

用 `tools/lkm-rust/run.sh` 一鍵驗證:在 amd64 Ubuntu 容器裡裝好核心與工具、編譯模組,再用同一顆核心在 `qemu-system-x86_64` 開機自動 `insmod`/`rmmod`。實測輸出:
```
myos_rust_hello        12288  0
[    1.88] myos_rust_hello: myos-rust: loaded! (safer than C)
[    1.89] myos_rust_hello: myos-rust: unloaded.
```
注意 Rust 的 `pr_info!` 會自動在前面加上模組名稱 `myos_rust_hello:`(C 要自己定義 `pr_fmt` 才有)。

> **版本差異**:Rust for Linux 的 API 還在快速演進。例如最新核心的 `samples/rust/rust_minimal.rs` 已經把 `author: "..."` 改成 `authors: ["..."]`。**以你手上核心版本的 `samples/rust/` 為準**,這也是讀大型原始碼的好練習。

**對照心得(作業)**:
- `impl kernel::Module` 的 `init` ↔ C 的 `module_init`;`Drop` ↔ `module_exit`。
- `pr_info!` ↔ C 的 `pr_info`(你的 `kprintf`)。
- Rust 用**型別系統**在編譯期擋掉一整類 C 常見的錯誤(空指標、use-after-free、資料競爭)—— 這正是 kernel 引入 Rust 的動機。你這學期在 C 裡踩過的坑(忘了清 bss、race condition、懸空指標),Rust 有機制在編譯期就攔下來。

> **定位**:這一週的目的不是學會 Rust,是**建立接口**。若你未來貢獻的工具以 Rust 為主,你知道它長怎樣、動機是什麼;若不是,你也只花了一週,並更懂 C 的危險在哪。

---

## 8. 畢業成就(必做)

**送出一個真實的 patch 或 PR。** 建議路徑:
1. 挑一個你這學期碰過、且有 `good first issue` 或文件可改的專案(Linux staging、QEMU、某個你在意的工具)。
2. 走完整流程:fork/clone → 開分支 → 改 → `checkpatch`/測試 → commit(`-s`)→ 送出(email 或 PR)。
3. 依 review 意見迭代到被接受(或至少收到第一輪 review)。

**驗收**:提供 patch/PR 連結或 mailing list 存檔連結;附上你收到的第一則 review 與你的回應。

---

## 9. 常見坑

| 症狀 | 原因 | 解法 |
|---|---|---|
| patch 被無視 | 沒 `get_maintainer` 寄對人、HTML 郵件、格式不符 | 用純文字、寄對 list、先過 `checkpatch` |
| PR 被要求改 commit | 一個 commit 混多件事、訊息太隨便 | 一 commit 一事、`rebase -i` 整理、寫清楚 why |
| review 意見看不懂 | 對子系統脈絡不熟 | 從你懂的子系統下手;讀該處 `Documentation/` |
| 心態受挫 | review 直接、等待久 | 這是常態;對事不對人,耐心迭代 |

---

## 10. 全課回顧:你走到哪了

```
模組 0-1  能開機、能對硬體輸出                  ← bare metal 起點
模組 2    char_device + kprintf                 ← 第一個通用介面
模組 3    記憶體 + list_head/container_of        ← kernel 基礎資料結構
模組 4    中斷 + 計時器（里程碑 X:開機真 Linux） ← 系統有心跳
模組 5    搶佔式多工                             ← OS 的魔法
模組 6    同步（里程碑 Y:寫 Linux LKM）          ← 踏進真 kernel
模組 7    使用者/核心分離 + syscall + MMU        ← 保護與隔離
模組 8    block_device + VFS + FAT               ← 抽象的高潮
模組 9    整合 shell                             ← 一個能用的 OS
模組 10   framebuffer                            ← 抽象兌現、GUI 地基
模組 11   contributor + Rust                     ← 從讀者變貢獻者
```

你從「剛學完 C」出發,現在:
- **由底向上理解了 OS**:每個子系統都親手做過最小真實版。
- **看得懂 Linux kernel**:你做的每一層都對映到真實子系統,函式名都對得上;你能用工具追一條呼叫鏈。
- **具備貢獻能力**:走過完整的 patch/PR 流程,交出過真實貢獻。

三個目標都達成了。

---

## 11. 本模組檢查清單

- [ ] 會用 Elixir/ctags/cscope/git log/blame 讀陌生原始碼
- [ ] 能追一條 `write()` 到底層的呼叫鏈,對照自己做過的層
- [ ] 熟悉 Git 貢獻流程(branch/commit/rebase/format-patch)
- [ ] 認得 mailing list 與 GitHub PR 兩種流程
- [ ] 知道如何找第一個貢獻點(文件/good-first-issue/staging)
- [ ] 淺嚐 Rust for Linux,能說出它與 C 模組的對映與動機
- [ ] ★ 送出一個真實的 patch/PR(畢業成就)

---

## 12. 之後可以往哪走

- 深入某個子系統:排程(CFS/EEVDF)、記憶體(buddy/slub、頁表回收)、檔案系統(ext4、Btrfs)、網路協議棧。
- 把你的 toy OS 繼續長:完整 4 層頁表、寫入檔案系統、真 SD 驅動、USB、多核完善。
- 持續貢獻:從文件 → staging → 真實驅動 → 子系統功能,難度逐步爬升。
- 讀經典:《Understanding the Linux Kernel》、《Linux Device Drivers》、kernel 官方 `Documentation/`。

**恭喜你走完全程。** 你不只是「學過作業系統」,而是**親手從 0 打造過一個**,並且看得懂那個跑在幾十億台裝置上的真實 kernel。這正是這門課從第一天就為你設計的終點。
