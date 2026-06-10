# Level 3: 異構雙核與協作式微型 RTOS (Heterogeneous Dual-Core & Cooperative Micro-RTOS)

本文件詳細記錄了 Level 3 的實作設計、核心架構以及如何在 QEMU 模擬器中獨立載入兩個不同的 ELF 執行檔運行。

---

## 1. 核心概念與異構設計

在真正的異構多處理器 (AMP) 系統中，不同核心執行不同的作業系統或軟體。為此，本階段我們實作了**完全分離編譯**的架構：

1. **Core 0**：獨立編譯為 `core0.elf`，運行於裸機 (Bare-metal) 模式，起始位址為 `0x80000000`。
2. **Core 1**：獨立編譯為 `core1.elf`，起始位址為 `0x80200000`，內部實作一個協作式多工排程器 (Micro-RTOS)，並運行兩個並行任務。

```text
  實體記憶體空間 (DDR RAM) Layout:
  +------------------+ 0x80000000 (Core 0 程式碼與堆疊區)
  |    core0.elf     |
  +------------------+ 0x80100000 (共享記憶體通訊區: 鎖與環形緩衝區)
  |  shared memory   |
  +------------------+ 0x80200000 (Core 1 程式碼、堆疊與任務空間)
  |    core1.elf     | (內含 Task 1 & Task 2)
  +------------------+
```

### 1.1 QEMU 多 ELF 載入機制
我們利用了 QEMU 的 `-device loader` 參數，在啟動時自動載入兩顆核心的韌體：
```makefile
qemu-system-riscv64 -M virt -smp 2 -nographic -bios none \
    -device loader,file=core0/core0.elf \
    -device loader,file=core1/core1.elf
```
* **開機引導跳轉**：
  * QEMU 預設會讓 Hart 0 與 Hart 1 都從 `0x80000000` 執行（即 `core0/start.S`）。
  * 我們的 `core0/start.S` 第一步會讀取 `mhartid`：
    * 若為 Hart 0 $\rightarrow$ 正常初始化並執行 Core 0 程式。
    * 若為 Hart 1 $\rightarrow$ **直接執行暫存器跳轉指令 `jr` 跳轉至 `0x80200000`**，從而順利引導 Core 1 執行獨立編譯的 `core1.elf`！

### 1.2 協作式多工作業系統 (Cooperative RTOS) 原理
Core 1 沒有使用複雜的搶佔式中斷，而是實作了一個最精簡的**協作式任務排程器**：
* **任務控制塊 (TCB)**：每個任務擁有獨立的堆疊空間 `stack[1024]` 與當前的暫存器儲存指標 `sp`。
* **上下文切換 (Context Switch)**：
  * 當任務呼叫 `task_yield()` 時，會執行組合語言 `switch_context`。
  * `switch_context` 會將目前的暫存器（主要是被呼叫者保存暫存器 `s0-s11` 和返回位址 `ra`）壓入當前任務的堆疊中。
  * 然後將 `sp` 指針切換到下一個任務，從下一個任務的堆疊中彈出暫存器，並執行 `ret` 返回。

---

## 2. 異構共享變數的陷阱：全域變數與共享記憶體

在 Level 1 和 Level 2 中，因為是同一個執行檔，兩顆核心可以直接讀寫同名的全域變數（如 `print_lock`）。
**但是在 Level 3 中，這兩個執行檔是分開編譯的**！
* 如果我們在 `core0` 宣告 `int print_lock`，在 `core1` 也宣告 `int print_lock`，它們將會被分配在**完全不同**的實體記憶體位址！
* 這會導致 Core 0 和 Core 1 分別使用各自獨立的鎖，從而失去鎖的保護作用，造成串口輸出錯亂。

### 解決方案
我們將所有需要跨核心共用的變數，都打包到一個 `shared_layout` 結構體中，並強制指定讀寫固定位址 `0x80100000`：
```c
struct shared_layout {
    volatile uint32_t print_lock;        // 共用串口鎖
    volatile uint32_t ring_initialized;   // 共用初始化旗標
    struct ring_buffer ring;             // 共用無鎖佇列
};
#define SHARED_MEM_BASE 0x80100000
```
這與真實多核處理器（如 Milk-V Duo）中 Linux 與 RTOS 透過保留記憶體（Reserved Memory）通訊的架構完全一致！

---

## 3. Core 1 的任務分配

在 Core 1 內部，排程器管理兩個並行任務：
1. **Task 1 (`task1_read_shared_mem`)**：
   * 輪詢共用環形佇列。
   * 若無資料，主動呼叫 `task_yield()` 讓出 CPU 讓 Task 2 執行。
   * 若有資料，讀出字元並印在串口上。
2. **Task 2 (`task2_heartbeat`)**：
   * 每隔一段時間在串口上列印心跳計數器（`Heartbeat tick: X`）。
   * 隨後呼叫 `task_yield()`，讓出控制權給 Task 1。

---

## 4. 編譯與運行說明

1. 切換至 `level3_rtos` 目錄：
   ```bash
   cd /home/lilin/sx/kerq/level3_rtos
   ```
2. 編譯並運行：
   ```bash
   make clean && make && make run
   ```
3. **觀察日誌輸出**，你會同時看到：
   * Core 0 寫入字元的訊息。
   * Core 1 的 Task 1 從佇列讀出字元。
   * Core 1 的 Task 2 定期輸出的 `Heartbeat tick` 心跳訊息。
   * 這證實了 Core 0 與 Core 1 在各自獨立的二進位檔下完美協調，且 Core 1 成功實現了多工排程！
