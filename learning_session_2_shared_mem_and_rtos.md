# 學習紀錄：共享記憶體、無鎖環形佇列與多核心微型 RTOS 實作

本文件詳細記錄了第二階段學習的完整過程，涵蓋了從**同構共享記憶體通訊**到**異構獨立二進位檔載入**，並在副核心上從零實作**協作式微型即時作業系統 (Micro-RTOS)** 的所有技術細節與硬體原理。

---

## 階段一：Level 2 — 共享記憶體與無鎖環形佇列 (Lockless Ring Buffer)

在 Level 1 實現了硬體中斷 (IPI) 的基礎上，Level 2 的目標是實現**資料的傳輸**。我們採用了「單生產者單消費者 (SPSC)」模型。

### 1. 核心設計原理
* **共享記憶體 Window**：我們將 QEMU 模擬的 DDR RAM 中 `0x80100000` 開始的空間劃分為通訊區。
* **無鎖佇列 (SPSC Ring Buffer)**：
  * **Head (寫入指標)**：僅由 Core 0 (生產者) 修改與推進，Core 1 僅讀取。
  * **Tail (讀取指標)**：僅由 Core 1 (消費者) 修改與推進，Core 0 僅讀取。
  * 由於沒有任何一個指標會同時被兩個核心修改，因此不需要傳統的 Mutex/Spinlock 鎖定，即可保證執行緒安全。
* **記憶體屏障 (Memory Barrier) 的必要性**：
  在多核心架構下，為了防止 CPU 或編譯器重排指令（例如：在資料尚未完全寫入 `data` 陣列前就推進了 `head` 指標，導致對端讀到垃圾資料），我們必須使用 `__sync_synchronize()` 強制同步快取與記憶體寫入順序。

### 2. 實驗結果與日誌分析
在將 Core 0 的寫入延遲設為較快、Core 1 的讀取延遲設為較慢時，我們觀察到了經典的「滿佇列阻塞」現象：
```text
[Core 1] Popped: A
[Core 0] Pushed: H
[Core 0] Buffer FULL! Waiting for Core 1 to read...
[Core 1] Popped: B
[Core 0] Pushed: I
```
* **佇列長度為 8，但容量為 7**：為區分「空」與「滿」，環形佇列必須保留一個空位。當 Core 0 推入第 7 個字元後，佇列飽和，Core 0 進入忙碌等待 (Busy Wait) 並印出 `Buffer FULL`。
* 當 Core 1 讀取一個字元後，佇列空出位置，Core 0 立刻感應並推入下一個字元，展示了極佳的同步控制。

---

## 階段二：Level 3 — 異構獨立編譯與微型 RTOS 實作

這是從「同構多核心 (SMP-like)」跨入「非對稱異構多核心 (AMP)」的關鍵一步。

```mermaid
graph TD
    subgraph 記憶體佈局 (RAM)
        C0[0x80000000: core0.elf 裸機]
        SM[0x80100000: 共用記憶體結構體]
        C1[0x80200000: core1.elf RTOS]
    end
    
    subgraph Core 0 (Hart 0)
        M0[main_core0] -->|Pushes data| SM
    end
    
    subgraph Core 1 (Hart 1)
        direction TB
        S1[start.S] -->|jr 0x80200000| C1
        C1 -->|Starts Scheduler| T1[Task 1: Read Queue]
        C1 -->|Starts Scheduler| T2[Task 2: Heartbeat]
        T1 <-->|Yields| T2
        T1 -->|Pops data| SM
    end
```

### 1. 異構獨立編譯與 QEMU 載入
在真實的 AMP 系統中，各個核心運行不同的韌體。我們將系統拆分為兩個獨立的專案：
* `core0.elf`：連結於 `0x80000000`，作為主引導與資料產生器。
* `core1.elf`：連結於 `0x80200000`，作為獨立的即時作業系統 (RTOS)。
* **QEMU 啟動參數**：使用 `-device loader` 將兩個 ELF 檔案加載至不同的實體記憶體區間。

### 2. 雙核開機蹦床跳轉 (Trampoline)
QEMU 啟動時預設會讓所有核心都從 `0x80000000` 執行。為了讓 Core 1 前往它專屬的執行檔，我們在 `core0/start.S` 中實作了引導跳轉：
```assembly
_start:
    csrr a0, mhartid
    li t0, 0
    beq a0, t0, boot_core0
    # Core 1 直接跳轉至 0x80200000 執行獨立的二進位檔
    li t0, 0x80200000
    jr t0
```

### 3. 異構共享變數的陷阱
當兩個二進位檔分開編譯時，全域變數（如串口鎖 `print_lock`）無法直接透過變數名稱共享（因為會被編譯器分配在各自獨立的記憶體位址）。
* **解決方案**：雙方必須嚴格對齊同一個硬體記憶體結構體 `struct shared_layout`，並將其基底位址固定映射在 `0x80100000`。
* 這實現了**物理級別的共享記憶體**，解決了串口 Log 輸出衝突的問題。

### 4. 協作式微型 RTOS 實作細節
我們在 Core 1 內部，不依賴任何外部庫，從零實作了協作式排程器：
* **Context Switch (上下文切換)**：
  在 `core1/switch.S` 中，我們透過彙編保存了當前任務的**被呼叫者保存暫存器 (Callee-saved registers: `s0-s11`, `ra`)** 到該任務的獨立堆疊中，切換 `sp` 指針後再行復原。
  ```assembly
  switch_context:
      addi sp, sp, -104
      sd ra, 0(sp)
      sd s0, 8(sp)
      ... (儲存 s1-s11)
      sd sp, 0(a0)  # 保存舊 SP
      mv sp, a1     # 切換新 SP
      ld ra, 0(sp)  # 復原新任務暫存器
      ...
      addi sp, sp, 104
      ret
  ```
* **協作排程**：
  任務透過主動呼叫 `task_yield()` 切換上下文，避免了時鐘中斷與搶佔所帶來的底層複雜度，以極簡的代碼實現了並行任務管理。

### 5. 運行結果驗證
執行 `make run` 後，輸出結果如下：
```text
[Core 0] Buffer FULL. Waiting for Core 1 task...
[Core 1 Task 2] Heartbeat tick: 9
[Core 1 Task 1] Popped: J
[Core 0] Pushed: Q
```
* **Task 2 的心跳列印** 與 **Task 1 的佇列讀取** 交織輸出，證實排程器完美運作。
* Core 0 的寫入與 Core 1 的讀取完美同步，且串口鎖成功阻止了輸出內容的碎裂與錯亂。

---

## 總結與下一步學習規劃
今天我們掌握了 AMP 架構的核心：**記憶體隔離、暫存器跳轉引導、硬體級共享記憶體、以及多工排程器的上下文切換本質**。

**下一步：Level 4 — Linux + RTOS OpenAMP 通訊**
我們將探討當 Core 0 運行龐大的 Linux 作業系統時，如何利用標準的 RPMsg/OpenAMP 框架，在核心層面與 Core 1 的 RTOS 進行標準化、基於中斷驅動的通訊。這也是 Milk-V Duo 上最真實的量產應用場景。
