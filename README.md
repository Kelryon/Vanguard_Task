# Vanguard Task 1 — STM32F103C8T6 + FreeRTOS 周期任务

Vanguard 战队考核任务 **Task1** 的工程：在 STM32F103C8T6 上用 STM32CubeMX 生成 HAL 骨架，接入 FreeRTOS 内核，把 HAL 时基从 SysTick 迁到 TIM4；用一个 LED 周期任务验证调度器运行，并通过 USART2 把每次翻转的实际 tick 间隔打印出来，用于分析任务周期误差。

> 定位说明：这是考核任务的第一阶段工程，不是产品固件。当前只有 1 个用户任务（LED 周期任务），串口只做**发送**（文本上报周期），**接收与协议解析尚未实现**。

---

## 仓库与提交

| 项目 | 内容 |
| --- | --- |
| 仓库地址 | https://github.com/FrzN2008/Vanguard_Task |
| 默认分支 | `main`（本任务不另开分支，`task1` 工程位于 `Task1/` 目录） |
| 提交入口 | 将本仓库链接粘贴到「任务提交处」文档 |
| README 要求 | 按任务提交要求，使用树状文件结构说明工程存放格式（见下方「目录结构」） |

---

## 硬件与工具链

| 项目 | 配置 |
| --- | --- |
| MCU | STM32F103C8T6（Cortex-M3，64 KB Flash / 20 KB SRAM，LQFP48） |
| 板卡 | 自定义板（CubeMX 中 `board=custom`） |
| 外部晶振 | HSE 8 MHz（PD0 / PD1） |
| 系统主频 | 72 MHz（HSE 8 MHz × PLL9，AHB 72 / APB1 36 / APB2 72） |
| RTOS | FreeRTOS Kernel **V11.1.0**，`heap_4`，抢占式调度 |
| 生成工具 | STM32CubeMX 6.15.0，固件包 STM32Cube FW_F1 V1.8.7 |
| 工具链 | STM32CubeIDE / MCU ARM GCC |
| 调试接口 | SWD（PA13 = SWDIO，PA14 = SWCLK） |
| 串口 | USART2，PA2 = TX / PA3 = RX，115200 8-N-1（当前用于输出周期测量结果；RX 已初始化但未启用接收） |

---

## 1. 项目解决什么问题

裸机 `while(1)` 轮询写法在考核任务里会遇到两个具体障碍：

1. **多任务无法并行**：一旦加入按键扫描、串口收发、电机控制，轮询结构会把各功能耦合在一起，任何一个 `HAL_Delay` 都会拖死其他逻辑。
2. **HAL 与 RTOS 争抢 SysTick**：FreeRTOS 启动后 SysTick 归内核调度使用，而 STM32 HAL 默认也用 SysTick 做 1 ms 时基，两者直接冲突，`HAL_Delay` 会失效或时序漂移。

本项目把这两件事一次性解决，给出一个「能编译、能烧录、现象可验证、可继续叠加任务」的骨架：

- 时钟、GPIO、串口由 CubeMX 生成（开启独立 `.c/.h` 对），用户代码只写在 `USER CODE` 区块内，重新生成不丢代码；
- HAL 时基改由 **TIM4** 提供 1 ms 中断，SysTick 完整让给 FreeRTOS；
- 内核跑起来后创建一个 LED 任务，用 1 Hz 闪烁作为「系统活着且调度正常」的可视证据；
- 每次翻转后读取 `xTaskGetTickCount()`，把实际间隔（tick 数与毫秒数）从 USART2 打印出来 —— 对应任务要求一第 3 条「记录连续若干次翻转的时间间隔，分析任务周期」。

后续的事件任务（队列 + DMA 串口解析）可以直接在这个骨架上叠加，不必再处理移植问题。

---

## 2. 主要功能

| 功能 | 代码位置 | 说明 |
| --- | --- | --- |
| 72 MHz 时钟初始化 | `Core/Src/main.c` → `SystemClock_Config()` | HSE 8 MHz 经 PLL×9 → 72 MHz，Flash 等待周期 2 |
| HAL 时基迁移到 TIM4 | `Core/Src/stm32f1xx_hal_timebase_tim.c` + `Core/Src/main.c` | `HAL_InitTick()` 用 TIM4 产生 1 ms 中断；`TIM4_IRQHandler` → `HAL_TIM_IRQHandler()` → `HAL_TIM_PeriodElapsedCallback()` 里调 `HAL_IncTick()`；TIM4 中断优先级 15 |
| FreeRTOS 启动 | `Core/Src/main.c` → `USER CODE BEGIN 2` | `xTaskCreate(vLED_GREENTask, "LED_GREEN", 128, NULL, 1, NULL)` → `vTaskStartScheduler()` |
| LED 周期任务 | `Task/Src/led_task.c` → `vLED_GREENTask()` | 每 500 ms 用 `HAL_GPIO_TogglePin()` 翻转 PA7；翻转后读 tick，算出与上一次翻转的实际间隔 |
| 周期测量 | `Task/Src/led_task.c` | `xTaskGetTickCount()` 取前后两次 tick 差，`delta_ticks * portTICK_PERIOD_MS` 换算成 ms |
| 串口文本上报 | `Task/Src/led_task.c` → `uart_send_text()` | `snprintf` 组行后 `HAL_UART_Transmit()` 阻塞发送，单次超时 50 ms，115200 8-N-1 |
| 三色 LED GPIO 初始化 | `Core/Src/gpio.c` → `MX_GPIO_Init()` | PA6（蓝）、PA7（绿）、PB0（红）推挽输出、无上下拉、低速，上电默认输出低 |
| 串口初始化 | `Core/Src/usart.c` → `MX_USART2_UART_Init()` | 115200 8-N-1、无流控；`HAL_UART_MspInit()` 配 PA2 复用推挽、PA3 浮空输入。**接收方向尚未启用** |

### FreeRTOS 关键配置（`Core/Inc/FreeRTOSConfig.h`）

| 宏 | 值 | 含义 |
| --- | --- | --- |
| `configCPU_CLOCK_HZ` | 72 000 000 | 内核时钟 |
| `configTICK_RATE_HZ` | 1000 | 1 个 tick = 1 ms，`pdMS_TO_TICKS(500)` = 500（本轮为精确测周期，已从 100 Hz 提到 1000 Hz） |
| `configMAX_PRIORITIES` | 5 | 可用优先级 0–4，LED 任务用 1 |
| `configMINIMAL_STACK_SIZE` | 128 words | 512 B |
| `configTOTAL_HEAP_SIZE` | 4096 B | 总堆 4 KB（`heap_4`） |
| `configUSE_PREEMPTION` | 1 | 抢占式调度 |
| `configUSE_TIMERS` | 1 | 启用软件定时器任务（优先级 4、栈 128 words） |
| `configMAX_SYSCALL_INTERRUPT_PRIORITY` | `5 << 4` | 优先级数值 ≥ 5 的中断才允许调 FreeRTOS API |
| `configCHECK_FOR_STACK_OVERFLOW` | 0 | **栈溢出检测关闭**，调试期建议临时改为 2 |

> **中断向量走的是 Direct Routing**：`Core/Startup/startup_stm32f103c8tx.s` 里 SVCall / PendSV / SysTick 三个向量已直接指向 `FreeRTOS/Src/port.c` 的 `vPortSVCHandler` / `xPortPendSVHandler` / `xPortSysTickHandler`，没有使用 `#define` 重映射。因此 `stm32f1xx_it.c` 里那个空的 `SysTick_Handler()` 实际上**永远不会被调用**，别往里加 HAL 计时代码。

### 启动流程

```mermaid
flowchart TD
    A[上电 / 复位] --> B["HAL_Init()<br/>首次配置 TIM4 1 ms 时基"]
    B --> C["SystemClock_Config()<br/>HSE 8 MHz × 9 = 72 MHz"]
    C --> D["MX_GPIO_Init()<br/>PA6 / PA7 / PB0 推挽输出，默认低"]
    D --> E["MX_USART2_UART_Init()<br/>115200 8-N-1"]
    E --> F["xTaskCreate(vLED_GREENTask)<br/>优先级 1，栈 128 words"]
    F --> G["vTaskStartScheduler()<br/>SysTick 交给内核，TIM4 继续供 HAL 计时"]
    G --> H["空闲任务 + 定时器任务 + LED 任务并发运行"]
    H --> I["LED 任务：PA7 每 500 ms 翻转，并打印实际 tick 间隔"]
```

### 目录结构

```
Vanguard_Task/                     # 仓库根（README 与 .gitignore 在这一层）
├── .gitignore                     # 排除 Debug/ 构建产物与二进制文件
├── README.md                      # 仓库说明（本文件）
└── Task1/                         # 任务一：CubeIDE 工程根（.project 在这一层）
    ├── Task1.ioc                  # CubeMX 工程配置
    ├── .cproject / .project       # CubeIDE 工程文件
    ├── .mxproject                 # CubeMX 生成记录
    ├── STM32F103C8TX_FLASH.ld     # 链接脚本
    ├── Task1 Debug.launch         # CubeIDE 调试启动配置
    ├── Core/
    │   ├── Inc/
    │   │   ├── main.h             # LED 引脚宏定义
    │   │   ├── gpio.h / usart.h   # 外设初始化声明，usart.h 中 extern huart2
    │   │   ├── FreeRTOSConfig.h   # 内核配置（tick 1000 Hz、堆 4 KB）
    │   │   ├── stm32f1xx_hal_conf.h
    │   │   └── stm32f1xx_it.h
    │   ├── Src/
    │   │   ├── main.c             # 时钟、任务创建、HAL 回调
    │   │   ├── gpio.c / usart.c   # GPIO 与 USART2 初始化（含 MspInit）
    │   │   ├── stm32f1xx_hal_timebase_tim.c  # TIM4 1 ms 时基
    │   │   ├── stm32f1xx_it.c     # 中断入口
    │   │   ├── stm32f1xx_hal_msp.c
    │   │   ├── system_stm32f1xx.c
    │   │   └── syscalls.c / sysmem.c
    │   └── Startup/startup_stm32f103c8tx.s  # 向量表（SVCall/PendSV/SysTick 直连 port.c）
    ├── Drivers/                   # CMSIS + STM32F1xx HAL 驱动
    ├── FreeRTOS/
    │   ├── Inc/                   # 内核头文件（tasks.h、queue.h、semphr.h …）
    │   └── Src/                   # tasks.c / queue.c / port.c / heap_4.c …
    └── Task/
        ├── Inc/led_task.h         # 任务声明，含 stdio.h / string.h / usart.h
        └── Src/led_task.c         # LED 周期任务 + tick 测量 + 串口上报
```

> `Debug/` 由 CubeIDE 编译时生成，已被 `.gitignore` 排除，不在仓库中。

---

## 3. 安装方法

### 前置条件

- **STM32CubeIDE**（工程由 CubeMX 6.15.0 生成；版本过旧可能无法识别该工程格式，建议用与固件包同期或更新的版本）
- **ST-Link 驱动**（ST-Link V2 / 板载 ST-Link 均可），如需单独烧录可装 STM32CubeProgrammer
- 目标板具备 8 MHz HSE 晶振（此工程依赖外部晶振，无晶振会启动失败，见文末常见问题）
- 观察串口需要 USB-TTL 模块（3.3 V 电平）

### 获取代码

```bash
git clone https://github.com/FrzN2008/Vanguard_Task.git
cd Vanguard_Task
```

### 导入工程

1. CubeIDE 菜单 **File → Open Projects from File System…**
2. Import source 选择 **`Vanguard_Task/Task1`** 目录（注意：选 `Task1`，不是仓库根目录，`.project` 在这一层）
3. Finish，等待索引完成
4. 若提示固件包缺失：**Help → Manage Embedded Software Packages** 安装 *STM32Cube FW_F1 V1.8.7*，或允许 CubeMX 迁移到本机已有版本（迁移可能改动 HAL 文件，介意就用 1.8.7）
5. **Project → Build Project**（默认 Debug 配置）

> 仓库里**不含 `Debug/` 目录**：`.gitignore` 已排除全部编译产物（`.elf`、`.map`、`.o`、`.d` 等）。克隆后第一次必须自己在 IDE 里编译，才会生成 `Debug/Task1.elf`。

---

## 4. 使用方法

### 接线

| 信号 | MCU 引脚 | 接到 |
| --- | --- | --- |
| 3V3 | 3.3V | ST-Link 3.3V（或独立供电，务必共地） |
| GND | GND | ST-Link GND |
| SWDIO | PA13 | ST-Link SWDIO |
| SWCLK | PA14 | ST-Link SWCLK |
| 绿色 LED | PA7 | LED 阳极（代码按**高电平点亮**假设，若板上为低电平点亮则现象相反） |
| 蓝色 LED | PA6 | 本版本不使用，保持低电平 |
| 红色 LED | PB0 | 本版本不使用，保持低电平 |
| 串口 TX | PA2 | USB-TTL 模块 RX（115200 8-N-1，持续输出测量行） |
| 串口 RX | PA3 | USB-TTL 模块 TX（当前未启用接收，可不接） |

### 编译与烧录

1. `Project → Build Project`，确认 0 error
2. 点击工具栏 **Debug**（或右键工程 → Debug As → STM32 C/C++ Application），工程自带启动配置 `Task1 Debug.launch`
3. 首次下载会提示切换固件 / 选择调试探头，按板子实际情况选 ST-Link
4. 下载完成后点 **Resume（F8）** 让程序全速运行

### 预期现象

上电或复位后约几十毫秒内，**PA7 上的绿色 LED 以 1 Hz 闪烁**（亮 0.5 s、灭 0.5 s），PA6 / PB0 全程不亮。同时串口助手（115200 8-N-1）会每 500 ms 收到一行：

```
delta=502 tick, 502 ms
```

LED 稳定闪烁 + 串口稳定输出，说明时钟、TIM4 时基、FreeRTOS 调度与串口发送都正常。

### 记录并分析任务周期

1. 打开串口助手（或 VOFA+ 的文本模式），波特率 115200，接收区设为文本 / ASCII
2. 连续记录 20～30 行输出，按下面的口径读：
   - 第 1 行 ≈ `500 tick`：基准在任务第一次翻转时建立，尚未叠加打印耗时；
   - 之后稳定在 `500 ~ 503 tick`，多数为 `502`：多出的约 2 ms 是 `HAL_UART_Transmit` **阻塞发送** 24 字节本身消耗的时间；
   - 偶发 `501` 或 `503` 属于 tick 对齐与中断延迟的正常抖动。
3. 判断依据：**没有持续增大或周期性跳变**（例如突然 600、400）就说明周期任务稳定；若持续漂移，检查是否有更高优先级任务长期占用 CPU、或串口发送超时（返回非 `HAL_OK`）。

### 修改闪烁周期

编辑 `Task/Src/led_task.c` 顶部的宏：

```c
#define LED_HALF_PERIOD_MS  500u   // 半周期，单位 ms；改小 = 闪得更快
```

任务体内部是「延时 → 翻转 → 测间隔 → 打印」的循环：

```c
vTaskDelay(pdMS_TO_TICKS(LED_HALF_PERIOD_MS));
HAL_GPIO_TogglePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin);
```

注意 tick 为 1000 Hz，1 tick = 1 ms，`pdMS_TO_TICKS(500)` = 500。

### 新增一个任务

1. 在 `Task/Inc` 新建头文件、`Task/Src` 新建源文件（`Task` 已是工程源码目录，`Task/Inc` 已在 include path 中，无需改工程配置）
2. 在 `Core/Src/main.c` 的 `/* USER CODE BEGIN Includes */` 中包含头文件
3. 在 `/* USER CODE BEGIN 2 */` 中、`vTaskStartScheduler()` **之前**调用 `xTaskCreate(...)`
4. 任务体必须是死循环，且用 `vTaskDelay` / `vTaskDelayUntil` 让出 CPU

> 堆只有 4 KB，已被空闲任务、定时器任务、LED 任务占去一半左右，实际大约还能再加 2～3 个 128 words 栈的任务（串口事件任务还需要队列内存）。再加任务请同步调大 `configTOTAL_HEAP_SIZE`。

### 使用约束

- **不要在任务里用 `HAL_Delay()`**：它是阻塞忙等，会占满 CPU、拖垮其他任务，任务延时请用 `vTaskDelay()`。
- **不要占用 TIM4**：它已经是 HAL 的 1 ms 时基，另做定时器请换 TIM2/TIM3。
- 中断里调 FreeRTOS API 时，该中断优先级数值必须 ≥ 5（`configMAX_SYSCALL_INTERRUPT_PRIORITY = 5 << 4`），否则会破坏内核临界区。
- `configASSERT` **已开启**（断言失败时关中断并死循环，调试器可直接停在出错行）；但栈溢出检测（`configCHECK_FOR_STACK_OVERFLOW`）仍为 0，压测阶段建议改成 2 并实现 `vApplicationStackOverflowHook`。

---

## 5. 输入输出示例

### 输入

本版本没有外部输入信号，唯一的「输入」是供电与下载：

| 输入 | 说明 |
| --- | --- |
| 3.3 V 供电 | 板子与 ST-Link 共地 |
| SWD 下载 | 烧录 `Debug/Task1.elf`，复位后自动运行 |
| 外部信号 | 无（未接按键、未启用串口接收、无 ADC） |

### 输出

| 输出 | 引脚 | 电平 / 时序 |
| --- | --- | --- |
| 绿色 LED 驱动 | PA7 | 3.3 V 保持 500 ms → 0 V 保持 500 ms，周期 1000 ms，占空比 50%，频率 1 Hz |
| 蓝色 LED 驱动 | PA6 | 恒定 0 V（初始化后不再操作） |
| 红色 LED 驱动 | PB0 | 恒定 0 V（初始化后不再操作） |
| USART2 TX | PA2 | 每 500 ms 一行 ASCII：`delta=<tick> tick, <ms> ms\r\n`，115200 8-N-1 |

### 时序波形

```
     |           |           |           |           |           |
     0         250         500         750        1000        1250  t / ms
PA7  ‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾‾\_______________________/‾‾‾‾‾‾‾‾‾‾‾‾‾‾
     亮                       灭                       亮
```

### 时序对照表

| 时刻 t (ms) | 任务动作 | PA7 电平 | 现象 |
| --- | --- | --- | --- |
| 0（任务首次被调度） | `HAL_GPIO_TogglePin()`，记录 `last_tick` | 高 | LED 亮 |
| 0 – 500 | `vTaskDelay(500 ticks)`，任务挂起 | 高 | LED 保持亮，CPU 让给其他任务 |
| 500 | 唤醒 → 翻转 → 读 tick、算 `delta` → 串口发送 | 低 | LED 灭，串口输出 `delta=500 tick, 500 ms` |
| 500 – 1000 | 再次延时 500 ticks | 低 | LED 保持灭 |
| 1000 | 循环：翻转 → 测间隔 → 发送 | 高 | 重新点亮，输出 `delta≈502 tick` |

### 串口输出示例

当前代码每次翻转都会打印一行，实际抓到的输出形如：

```
delta=500 tick, 500 ms
delta=502 tick, 502 ms
delta=502 tick, 502 ms
delta=501 tick, 501 ms
delta=502 tick, 502 ms
```

字段含义：

| 字段 | 含义 |
| --- | --- |
| `delta` | 本次翻转与上一次翻转之间的 tick 差 |
| `tick` | FreeRTOS 节拍计数（1000 Hz） |
| `ms` | 换算后的毫秒值（`delta × portTICK_PERIOD_MS`） |

> 若打印浮点数（如 `speed=100.00`），需要在链接器 Miscellaneous 中加 `-u _printf_float`；当前代码只打印整数，不需要该选项。

---

## 常见问题

**LED 完全不闪，程序像是卡住**
最可能是 HSE 没起振。`SystemClock_Config()` 中 `HAL_RCC_OscConfig()` 失败会进 `Error_Handler()` 的 `__disable_irq(); while(1);` 死循环，现象就是全灭不动。检查：板上是否焊了 8 MHz 晶振、负载电容是否匹配；用 CubeMX 临时改成 HSI 也能快速验证。

**LED 闪得明显偏慢或偏快**
确认 `SystemClock_Config()` 实际跑在 72 MHz（Debug 里看 `SystemCoreClock`），以及 `configTICK_RATE_HZ` 仍是 1000。若改过 tick 频率，`pdMS_TO_TICKS()` 会自动换算，无需改延时数值。

**串口助手收到乱码**
先确认波特率 115200、8 数据位、无校验、1 停止位；再确认 USB-TTL 是 3.3 V 电平并与板子共地。若只有第一行正常、后面全乱，检查发送是否超时（`HAL_UART_Transmit` 返回值是否为 `HAL_OK`）。

**串口没有输出，但 LED 在闪**
`uart_send_text()` 里长度为 0 时不会发送；确认 `snprintf` 返回正常、`huart2` 已由 `MX_USART2_UART_Init()` 初始化。也可以先在 `main.c` 的 `USER CODE BEGIN 2` 里直接发一条固定字符串验证链路。

**`delta` 稳定在 502 而不是 500**
正常。串口阻塞发送 24 字节约需 2 ms，这段时间叠加在下一轮延时之前，所以稳态间隔会比 500 多 1～3 tick。若要更精确，可改用 `vTaskDelayUntil()` 以固定周期推进，或把打印移到测量之后并单独统计。

**导入后一堆红叉、找不到 `led_task.h`**
多半是把仓库根目录当成工程导入了。`.project` 在 `Task1/` 内，请重新用 **Open Projects from File System** 选 `Vanguard_Task/Task1`。

**加了任务后一启动就进 HardFault**
优先查堆是否够用（`configTOTAL_HEAP_SIZE`）和任务栈是否溢出（把 `configCHECK_FOR_STACK_OVERFLOW` 改为 2，并实现 `vApplicationStackOverflowHook`）。

---

## 参考

- STM32F103C8T6 数据手册 / 参考手册 RM0008
- FreeRTOS Kernel V11.1.0 官方文档：https://www.freertos.org/
- STM32CubeMX / STM32CubeIDE 用户手册
