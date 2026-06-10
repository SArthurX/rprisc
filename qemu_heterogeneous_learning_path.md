# QEMU 異構多核 (AMP) 學習路徑規劃

本學習路徑旨在引導你從零開始，利用 QEMU 模擬器實作與學習**非對稱多處理 (Asymmetric Multiprocessing, AMP)** 系統開發。由於你的工作區中包含 Milk-V Duo 256M (搭載 CV1813H，雙核 RISC-V C906 異構硬體) 的系統鏡像，本路徑將特別針對 RISC-V 架構進行延伸設計。

---

## 學習地圖概覽

```mermaid
graph TD
    A[第一階段：理論奠基] --> B[第二階段：QEMU 模擬平台選擇]
    B --> C[第三階段：漸進式實作專案]
    C --> D[第四階段：Milk-V Duo 實機對齊]
    
    subgraph 第一階段
        A1[AMP/SMP 架構差異] --> A2[硬體 Mailbox / IPI 協定]
        A2 --> A3[OpenAMP & RPMsg 規範]
    end

    subgraph 第二階段
        B1[方案 A: RISC-V virt 雙核 AMP]
        B2[方案 B: ARM i.MX7D 異構雙核]
    end

    subgraph 第三階段
        C1[Level 1: 雙核 Bare-metal 啟動與 IPI]
        C2[Level 2: 共享記憶體與環形緩衝區]
        C3[Level 3: Core 0 裸機 + Core 1 RTOS]
        C4[Level 4: Linux + RTOS OpenAMP 通訊]
    end
```

---

## 第一階段：理論奠基 (Theoretical Foundation)

在動手寫程式碼之前，需理解多核通訊的基本原理：

### 1. 多核心架構分類
*   **SMP (Symmetric Multiprocessing)**：對稱多處理。多個相同架構的核心運行同一個作業系統實例（例如 Linux），由 OS 排程器動態分配任務至各核心。
*   **AMP (Asymmetric Multiprocessing)**：非對稱多處理。各核心運行獨立的作業系統或裸機程式，通常擁有獨立的記憶體空間，透過特定機制通訊。
*   **HMP (Heterogeneous Multiprocessing)**：異構多處理。系統中包含不同架構或不同規格的核心（例如 ARM Cortex-A + Cortex-M，或 Milk-V Duo 的 1GHz C906 + 700MHz C906）。

### 2. 異構多核通訊核心機制
*   **Mailbox / IPI (Inter-Processor Interrupt)**：硬體郵箱或處理器間中斷。用於發送極短的核心間訊號（通常是中斷觸發加上 32-bit/64-bit 的暫存器值），通知對端核心有事件發生。
*   **Shared Memory (共享記憶體)**：用於傳輸大量數據。兩端核心協議好一段實體記憶體位址，一端寫入、另一端讀取。
*   **RPMsg (Remote Processor Messaging)**：基於 VirtIO 的標準核心間通訊協議，提供類似 Socket 的 Channel 概念。
*   **OpenAMP**：學術與工業界標準的開源框架，實現了 `remoteproc`（生命週期管理，如啟動/停止協同處理器）與 `rpmsg`（核心間通訊）。

> **Milk-V Duo 256M 的異構設計：**
> * **Core 0 (大核)**：RISC-V C906 @ 1GHz，運行 Linux，負責網路、存儲與高複雜度運算。
> * **Core 1 (小核)**：RISC-V C906 @ 700MHz，運行 RT-Thread Smart 或 FreeRTOS，負責即時控制與感測器讀取。
> * 兩核心透過晶片內部的 **Mailbox** 硬體暫存器與保留的 **Shared DDR Memory** 進行通訊。

---

## 第二階段：QEMU 模擬平台選擇

利用 QEMU 學習 AMP 有兩條主流路徑。你可以根據興趣選擇：

### 方案 A：RISC-V `virt` 平台 (推薦，與 Milk-V 契合度高)
*   **優勢**：架構與 Milk-V Duo 一致（RISC-V 64）。
*   **QEMU 設置**：使用 `qemu-system-riscv64 -M virt -smp 2`。
*   **實作邏輯**：雖然兩顆核心相同，但我們可以透過自訂引導程式（Bootloader）引導 Core 0 進入 Linux，而將 Core 1 攔截並載入即時作業系統（RTOS）。

### 方案 B：ARM `mcimx7d-sabre` 平台 (開箱即用)
*   **優勢**：QEMU 原生模擬 NXP i.MX7D 晶片，該晶片真實包含 **2x Cortex-A7** 與 **1x Cortex-M4**。
*   **QEMU 設置**：使用 `qemu-system-arm -M mcimx7d-sabre` / `qemu-system-aarch64`。
*   **實作邏輯**：A7 運行 Linux，M4 運行 FreeRTOS，硬體架構天然異構，有現成的 NXP 官方 SDK 提供 OpenAMP 範例。

---

## 第三階段：漸進式實作專案

以下是為你規劃的四個動手層級，建議依序實作：

### Level 1: 雙核 Bare-metal 啟動與核心間中斷 (IPI)
*   **目標**：學會多核引導與最基本的中斷觸發。
*   **實作步驟**：
    1. 撰寫一個簡單的 Linker Script，將記憶體分為 Core 0 與 Core 1 區域。
    2. 編寫啟動組合語言，讀取 CPU ID (在 RISC-V 中讀取 `mhartid` 暫存器)。
    3. 如果 `mhartid == 0`，初始化 Core 0 棧空間，並跳轉至 `main_core0()`。
    4. 如果 `mhartid == 1`，使 Core 1 進入 WFI (Wait For Interrupt) 睡眠狀態。
    5. `main_core0` 初始化 UART 並印出歡迎詞，隨後寫入 CLINT (Core Local Interruptor) 暫存器向 Core 1 發送軟體中斷 (IPI)。
    6. Core 1 被中斷喚醒，印出 "Hello from Core 1"，並回到睡眠。

### Level 2: Lockless Ring Buffer 與共享記憶體
*   **目標**：不依賴作業系統，實作雙向數據傳輸。
*   **實作步驟**：
    1. 在記憶體中劃分一塊 `0x80000000` 開始的共享區域。
    2. 定義一個無鎖環形佇列 (Lockless Ring Buffer)，設計讀/寫指標。
    3. Core 0 作為生產者寫入字串，並發送 IPI 通知 Core 1。
    4. Core 1 接收中斷後，讀取共享記憶體中的佇列數據並透過自己專屬的模擬串口輸出。

### Level 3: 引入 RTOS (Core 0 Linux / Bare-metal + Core 1 RTOS)
*   **目標**：在協同處理器上引入作業系統，提供多任務與即時性。
*   **實作步驟**：
    1. 移植 FreeRTOS 或 RT-Thread 至 Core 1 的記憶體位址運行。
    2. Core 0 可以是簡化版的 Monitor 或 Linux。
    3. 實作以中斷驅動的 Mailbox 驅動程式，將其與 RTOS 的訊號量 (Semaphore) 或事件集 (Event Group) 結合。

### Level 4: 完整 Linux + RTOS (OpenAMP / RPMsg)
*   **目標**：比照真實工業界標準，實現 Linux 與 RTOS 的標準通訊。
*   **實作步驟**：
    1. 在 Core 0 上執行 Linux 核心。
    2. 配置 Linux Device Tree (DTS)，保留一段實體記憶體給 Core 1，並宣告 `reserved-memory` 與 `remoteproc` 節點。
    3. 編譯 Core 1 的 RTOS 韌體為 ELF 格式。
    4. 在 Linux 中使用 `echo firmware.elf > /sys/class/remoteproc/remoteproc0/firmware` 載入並啟動 Core 1。
    5. 載入 `rpmsg_client_sample` 核心模組，在 `/dev` 下生成通道，進行 User-space 通訊測試。

---

## 第四階段：Milk-V Duo 實機對齊 (Aligning to Hardware)

當你在 QEMU 掌握了上述機制後，可以直接對齊你工作區中的 Milk-V Duo 鏡像：

1.  **映像檔分析**：
    我們可以使用工具掛載 `milkv-duo256m-musl-riscv64-sd_v2.0.1.img`，提取其 `boot.sd`、`fip.bin` (包含第一階段引導與 OpenSBI) 以及 Linux 核心與裝置樹。
2.  **SDK 編譯**：
    下載 Milk-V Duo SDK，了解編譯系統如何將 `rtos.bin` (運行在 Core 1 的 FreeRTOS) 與 Linux 打包進同一個引導介質中。
3.  **核心對應**：
    對比你在 Level 4 學到的 `remoteproc`，觀察 Milk-V 系統中 `/sys/class/remoteproc` 的配置，並在實機上執行核心間通訊範例。

---

## 隨時更新記錄區

| 日期 | 進度狀態 | 遭遇問題 / 備註 | 下一步行動 |
| :--- | :--- | :--- | :--- |
| 2026-06-10 | 已選定 RISC-V `virt` 平台 | 規劃完成，決定從 RISC-V 開始以利對應 Milk-V Duo 架構與學習 RISC-V ISA | 準備 RISC-V 交叉編譯器與 QEMU 環境，並設計 Level 1 Bare-metal 雙核引導 |
| 2026-06-10 | 已完成 **Level 1: 雙核 Bare-metal 啟動與 IPI** | 成功使用 QEMU 模擬雙核心啟動，並透過 CLINT 傳送處理器間中斷 (IPI)。中斷先於 `main_core1` 執行的順序驗證了 RISC-V 的非同步中斷特性 | 進行 **Level 2: 共享記憶體與環形緩衝區** 的無鎖佇列資料傳輸實作 |
| 2026-06-10 | 已建立 **Level 2: 共享記憶體與環形緩衝區** 程式碼與教學 | 完成了 SPSC 無鎖環形佇列與記憶體屏障機制（Memory Barrier）的程式碼框架設計，並編寫了詳細解說文件。 | 由使用者在終端機編譯並執行 Level 2，觀察緩衝區「滿」與「空」的輪詢交替狀態。 |

---
*提示：本學習路徑已記錄在工作區的 [qemu_heterogeneous_learning_path.md](file:///home/lilin/sx/kerq/qemu_heterogeneous_learning_path.md)，我們將隨時追蹤並更新你的學習進度。*
