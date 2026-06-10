# Level 1: 雙核 Bare-metal 啟動與 IPI 中斷詳細解析

本文件詳細記錄了 Level 1 的實作細節、核心概念以及程式碼每一部分的運作原理。

---

## memory mapping
[qemu/hw/riscv/virt.c](https://github.com/qemu/qemu/blob/master/hw/riscv/virt.c)
```c
static const MemMapEntry virt_memmap[] = {
    [VIRT_DEBUG] =        {        0x0,         0x100 },
    [VIRT_MROM] =         {     0x1000,        0xf000 },
    [VIRT_TEST] =         {   0x100000,        0x1000 },
    [VIRT_RTC] =          {   0x101000,        0x1000 },
    [VIRT_CLINT] =        {  0x2000000,       0x10000 },
    [VIRT_ACLINT_SSWI] =  {  0x2F00000,        0x4000 },
    [VIRT_PCIE_PIO] =     {  0x3000000,       0x10000 },
    [VIRT_IOMMU_SYS] =    {  0x3010000,        0x1000 },
    [VIRT_PLATFORM_BUS] = {  0x4000000,     0x2000000 },
    [VIRT_PLIC] =         {  0xc000000, VIRT_PLIC_SIZE(VIRT_CPUS_MAX * 2) },
    [VIRT_APLIC_M] =      {  0xc000000, APLIC_SIZE(VIRT_CPUS_MAX) },
    [VIRT_APLIC_S] =      {  0xd000000, APLIC_SIZE(VIRT_CPUS_MAX) },
    [VIRT_UART0] =        { 0x10000000,         0x100 },
    [VIRT_VIRTIO] =       { 0x10001000,        0x1000 },
    [VIRT_FW_CFG] =       { 0x10100000,          0x18 },
    [VIRT_FLASH] =        { 0x20000000,     0x4000000 },
    [VIRT_IMSIC_M] =      { 0x24000000, VIRT_IMSIC_MAX_SIZE },
    [VIRT_IMSIC_S] =      { 0x28000000, VIRT_IMSIC_MAX_SIZE },
    [VIRT_PCIE_ECAM] =    { 0x30000000,    0x10000000 },
    [VIRT_PCIE_MMIO] =    { 0x40000000,    0x40000000 },
    [VIRT_DRAM] =         { 0x80000000,           0x0 },
};
```

## 1. 核心概念與硬體背景

在 RISC-V 架構中，每個獨立的執行緒（硬體核心）被稱為 **Hart (Hardware Thread)**。

### 1.1 多核心啟動機制
當 QEMU 帶有 `-bios none` 參數啟動時：
* 所有可用核心 (Hart 0 和 Hart 1) 都會同時從相同的進入點 `0x80000000` 開始執行程式碼。
* 因此，引導程式碼 (Bootloader) 必須在第一時間區分當前是哪一顆核心在運行，並分流它們的執行路徑。
* 區分方法是讀取控制狀態暫存器 (CSR) 中的 `mhartid` (Machine Hart ID)。

### 1.2 CLINT 與處理器間中斷 (IPI)
**CLINT (Core Local Interruptor)** 是 RISC-V 架構中負責處理軟體中斷與計時器中斷的硬體模組。
* 在 QEMU `virt` 平台中，CLINT 被映射在實體記憶體位址 `0x02000000`。
* **MSIP (Machine Software Interrupt Pending)** 暫存器：
  * Hart 0 的 MSIP 位址：`0x02000000`
  * Hart 1 的 MSIP 位址：`0x02000004`
* **觸發中斷**：向 Hart 1 的 MSIP 暫存器寫入 `1`，Hart 1 就會收到一個「機器模式軟體中斷 (Machine Software Interrupt)」。
* **清除中斷**：向該暫存器寫入 `0`，否則中斷訊號會一直維持（導致無限觸發中斷）。

---

## 2. 程式碼逐行詳解

### 2.1 啟動組合語言：`start.S`
這是系統上電後執行的第一段程式碼。

```assembly
.section .init
.global _start

_start:
    # 1. 關閉全局與局部中斷，確保初始化過程不被打擾
    csrw mstatus, zero
    csrw mie, zero

    # 2. 讀取 Hart ID
    csrr a0, mhartid
    li t0, 0
    beq a0, t0, boot_core0  # 如果是 Hart 0，進入 Core 0 啟動流程

    # 3. 避免 BSS 清除競爭 (Race Condition)
    # 由於所有核心同時啟動，若 Core 1 比 Core 0 快執行，此時 Core 0 還在清除 BSS 區，
    # 會把 Core 1 寫入的全域變數抹除。因此 Core 1 必須在此自旋等待。
wait_for_bss:
    la t0, bss_cleared
    lw t1, 0(t0)
    beqz t1, wait_for_bss

    li t0, 1
    beq a0, t0, boot_core1  # 如果是 Hart 1，進入 Core 1 啟動流程

park_other_cores:
    wfi                     # 其餘未用到的核心進入低功耗睡眠
    j park_other_cores
```

#### Core 0 啟動流程：
```assembly
boot_core0:
    la sp, stack0_end       # 設置 Core 0 專屬的堆疊空間
    
    # 清除 BSS 區段（將未初始化的全域變數清零）
    la t0, _bss_start
    la t1, _bss_end
clear_bss:
    bge t0, t1, jump_core0
    sd zero, 0(t0)
    addi t0, t0, 8
    j clear_bss

jump_core0:
    tail main_core0         # 跳轉到 C 語言的 main_core0
```

#### Core 1 啟動流程：
```assembly
boot_core1:
    la sp, stack1_end       # 設置 Core 1 專屬的堆疊空間
    
    # 設置中斷向量表位址 (mtvec) 指向我們的中斷入口
    la t0, trap_vector
    csrw mtvec, t0
    
    # 開啟機器模式軟體中斷 (MSI, mie 的 bit 3)
    li t0, 8  
    csrs mie, t0
    
    # 開啟全局中斷使能 (MIE, mstatus 的 bit 3)
    li t0, 8  
    csrs mstatus, t0

    tail main_core1         # 進入 Core 1 的 C 進入點
```

---

### 2.2 C 語言主程式：`main.c`

#### 記憶體映射與互斥鎖：
```c
// 透過 Data Section 確保初始化值在編譯時就寫入，避免被 BSS 清除覆蓋
volatile uint32_t bss_cleared __attribute__((section(".data"))) = 0;
volatile uint32_t print_lock __attribute__((section(".data"))) = 0;

// 自製簡單的自旋鎖 (Spinlock)，防止兩顆核心同時寫入串口造成畫面混亂
void lock_print(void) {
    while (__sync_lock_test_and_set(&print_lock, 1));
}
void unlock_print(void) {
    __sync_lock_release(&print_lock);
}
```

#### Core 0 控制邏輯：
```c
void main_core0(void) {
    // 釋放信號，通知 Core 1 可以繼續啟動了
    bss_cleared = 1;

    lock_print();
    uart_puts("[Core 0] Booted successfully!\n");
    uart_puts("[Core 0] Sending Software Interrupt (IPI) to Core 1...\n");
    unlock_print();
    
    // 寫入 Hart 1 的 MSIP 暫存器，觸發軟體中斷
    *CLINT_MSIP(1) = 1;

    while (1) {
        // Core 0 進入無窮迴圈
    }
}
```

#### Core 1 控制邏輯與中斷處理：
```c
void main_core1(void) {
    lock_print();
    uart_puts("[Core 1] Booted, entering low power state (WFI), waiting for IPI...\n");
    unlock_print();
    
    while (1) {
        __asm__ volatile("wfi"); // 執行 WFI 指令讓 CPU 進入低功耗睡眠，直到中斷發生
    }
}

// 當中斷觸發時，硬體會跳轉至 start.S 中的 trap_vector，隨後呼叫此函數
void c_trap_handler(uint64_t mcause, uint64_t mepc) {
    (void)mepc;
    
    // 判斷 mcause 是否代表 Machine Software Interrupt (最高位為 1，低位為 3)
    uint64_t is_interrupt = mcause & (1ULL << 63);
    uint64_t code = mcause & 0xff;
    
    if (is_interrupt && code == 3) {
        lock_print();
        uart_puts("[Core 1 Interrupt] Received IPI from Core 0!\n");
        uart_puts("[Core 1 Interrupt] Clearing IPI...\n");
        unlock_print();
        
        // 寫入 0 清除 CLINT 的中斷懸掛狀態，否則 mret 返回後會再次觸發中斷
        *CLINT_MSIP(1) = 0;
    }
}
```

---

## 3. 執行與觀察結果

當你在目錄下運行 `make run`，你將會看到：

1. **Core 0 啟動**，釋放 `bss_cleared`，並發送 IPI。
2. **Core 1 執行中斷使能**，此時 CLINT 的 MSIP 已經為 1，因此 Core 1 在準備進入 `main_core1` 之前就**立刻觸發中斷**，進入 `c_trap_handler` 並印出 `[Core 1 Interrupt] Received IPI...`。
3. 中斷處理完成後，寫入 0 清除 MSIP，執行 `mret` 返回，Core 1 才真正進入 `main_core1`，印出 `[Core 1] Booted, entering...`。

---

## 4. 簡化修改後的副作用分析 (Side Effects Analysis)

為了在 QEMU 上順利執行，可移除了「串口狀態檢查 (LSR)」與「自旋鎖 (Spinlock)」。這在虛擬環境中沒有問題，但在**真實硬體** 上會產生以下副作用：

### 副作用 1：移除 UART LSR 檢查的後果
* **QEMU 中的行為**：QEMU 是以軟體模擬串口，寫入的字元會「瞬間」被輸出至你的主機終端機，因此不等待緩衝區清空也不會出錯。
* **真實硬體上的副作用**：真實的晶片（例如 CV1813H）發送資料需要時間（由鮑率/Baud Rate 決定，如 115200 bps）。如果 CPU 寫入暫存器的速度大於硬體發送的速度，且沒有讀取 `LSR` 檢查緩衝區是否已空，**新的字元會直接覆蓋尚未發送的舊字元，導致終端機輸出亂碼或字元遺失**。
* **解決方案**：在硬體開發時，必須針對該硬體平台（i.MX7 或 CV181x）實作正確的 UART 驅動程式，等待傳送暫存器為空（THRE = 1）後再寫入下一個字元。

### 副作用 2：移除 `lock_print` (互斥鎖) 的後果
* **當前架構的安全原因**：目前 Core 0 與 Core 1 的行為是完全**時序互斥**的（Core 0 印完 -> 釋放鎖 -> 發送中斷 -> Core 1 被喚醒開始印字）。因此即使沒有鎖，兩者也不會同時寫入串口。
* **複雜系統中的副作用**：如果未來我們讓 Core 0 與 Core 1 同時執行背景任務並列印 Log，沒有互斥鎖保護，兩顆 CPU 同時寫入同一個串口暫存器，會導致**字元交錯交織**（例如 `[CCoorree 01]...`），甚至使串口狀態機異常。
* **解決方案**：在多核並行運作的環境中，必須實作**原子操作 (Atomic Operations)** 的自旋鎖，或是透過硬體 Mailbox 實現排隊機制，確保同一時間只有一個核心能寫入串口。

