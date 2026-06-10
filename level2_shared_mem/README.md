# Level 2: 共享記憶體與環形緩衝區 (Shared Memory & Lockless Ring Buffer) 詳細解析

本文件詳細記錄了 Level 2 的實作細節、核心概念以及程式碼中無鎖環形佇列的運作原理。

---

## 1. 核心概念與硬體背景

在非對稱多處理 (AMP) 系統中，多個核心彼此獨立運行。為了進行高效率、大數據量的通訊，最常用的方式是劃分出一段兩顆核心都能讀寫的實體記憶體空間，稱之為 **共享記憶體 (Shared Memory)**。

### 1.1 實體記憶體劃分
* 在 QEMU `virt` 平台中，實體 RAM 起始位址為 `0x80000000`。
* 我們的程式碼、全域變數與堆疊 (Stack) 通常只會佔用前幾百 KB。
* 因此，本範例中我們將 `0x80100000` (即 RAM 起始往後 1MB 處) 劃分為我們的通訊專區，這是一個完全安全且不會與程式產生衝突的位址。

### 1.2 單生產者單消費者 (SPSC) 無鎖環形佇列
為了避免 Core 0 寫入到一半時 Core 1 去讀取造成資料破碎，我們實作了無鎖環形佇列 (Lockless Ring Buffer)。

* **緩衝區結構**：
  ```c
  #define BUFFER_SIZE 8
  struct ring_buffer {
      char data[BUFFER_SIZE];
      volatile uint32_t head; // 寫入指標 (由 Core 0 修改)
      volatile uint32_t tail; // 讀取指標 (由 Core 1 修改)
  };
  ```
* **為什麼不需要鎖 (Lockless)？**
  * 因為 **`head` 只有 Core 0 會修改**，Core 1 僅讀取它來判斷是否有新資料。
  * 因為 **`tail` 只有 Core 1 會修改**，Core 0 僅讀取它來判斷緩衝區是否已滿。
  * 沒有任何一個變數會被兩顆核心同時寫入，因此在硬體層面上是完全安全的。

### 1.3 記憶體屏障 (Memory Barrier) 的必要性
在現代 CPU 中，編譯器為了優化效率可能會將指令重排 (Out-of-order execution)；CPU 亦可能因為 Store Buffer 的關係，讓寫入操作以不同的順序被其他核心看見。

例如，Core 0 執行這兩行：
```c
ring->data[ring->head] = send_char; // 步驟 A
ring->head = next_head;             // 步驟 B
```
如果 CPU 先把 `head` 的更新 (步驟 B) 廣播給 Core 1，但 `data` 的資料 (步驟 A) 還滯留在寫入快取中，Core 1 就會讀出**垃圾資料**。

為此，我們必須插入 **`__sync_synchronize()` (Memory Barrier)**。它會強迫 CPU 確保步驟 A 的寫入在步驟 B 的寫入之前，對整個系統的所有核心完全可見。

---

## 2. 程式碼逐行詳解

### 2.1 生產者：Core 0 (`main_core0`)
```c
void main_core0(void) {
    ring->head = 0;
    ring->tail = 0;
    __sync_synchronize(); // 確保指針歸零已寫入 RAM

    bss_cleared = 1;
    ring_initialized = 1; // 喚醒 Core 1

    char send_char = 'A';
    while (1) {
        uint32_t next_head = (ring->head + 1) % BUFFER_SIZE;
        
        // 1. 判斷緩衝區是否已滿
        while (next_head == ring->tail) {
            lock_print();
            uart_puts("[Core 0] Buffer FULL! Waiting for Core 1 to read...\n");
            unlock_print();
            delay(1000000); // 滿了就等待，並暫時釋放控制權
        }

        // 2. 寫入資料
        ring->data[ring->head] = send_char;
        
        // 3. 屏障：確保資料寫入完成後，才去更新 Head
        __sync_synchronize();
        
        ring->head = next_head;

        lock_print();
        uart_putc('[');
        uart_puts("Core 0] Pushed: ");
        uart_putc(send_char);
        uart_putc('\n');
        unlock_print();

        // 循環產生 'A' ~ 'Z'
        send_char++;
        if (send_char > 'Z') send_char = 'A';

        delay(2000000); // 生產速度稍快
    }
}
```

### 2.2 消費者：Core 1 (`main_core1`)
```c
void main_core1(void) {
    while (!ring_initialized); // 等待 Core 0 初始化完成

    while (1) {
        // 1. 判斷緩衝區是否為空 (head == tail)
        while (ring->head == ring->tail) {
            // 沒新資料就持續輪詢 (Busy Poll)
        }

        // 2. 讀取資料
        char recv_char = ring->data[ring->tail];

        // 3. 屏障：確保資料讀取完成後，才去更新 Tail 告知生產者空間已釋放
        __sync_synchronize();

        ring->tail = (ring->tail + 1) % BUFFER_SIZE;

        lock_print();
        uart_putc('[');
        uart_puts("Core 1] Popped: ");
        uart_putc(recv_char);
        uart_putc('\n');
        unlock_print();

        delay(4000000); // 消費速度稍慢，藉此觸發「緩衝區爆滿」的機制
    }
}
```

---

## 3. 執行與觀察重點

1. 進入 `level2_shared_mem` 目錄並執行：
   ```bash
   make && make run
   ```
2. 你將會觀察到：
   * Core 0 開始高速推入資料（Pushed: A, B, C, D...）。
   * Core 1 開始讀取資料。
   * 因為 Core 1 讀取的速度故意被調慢（Core 0 的延遲是 `2000000`，Core 1 的延遲是 `4000000`），大約經過幾輪後，**緩衝區就會被塞滿**。
   * 你會看到 Core 0 印出：`[Core 0] Buffer FULL! Waiting for Core 1 to read...`。
   * 隨後 Core 1 讀取了一個字元釋放空間，Core 0 便再度推入下一個字元。
