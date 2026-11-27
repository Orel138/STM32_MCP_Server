<a name="readme-top"></a>

<h1 align="center">
  <br> STM32 MCP Server <br>
</h1>

<div align="center">

[![Orel138 - STM32_MCP_Server](https://img.shields.io/static/v1?label=Orel138&message=STM32_MCP_Server&color=blue&logo=github)](https://github.com/Orel138/STM32_MCP_Server "Go to GitHub repo")
[![stars - STM32_MCP_Server](https://img.shields.io/github/stars/Orel138/STM32_MCP_Server?style=social)](https://github.com/Orel138/STM32_MCP_Server)
[![forks - STM32_MCP_Server](https://img.shields.io/github/forks/Orel138/STM32_MCP_Server?style=social)](https://github.com/Orel138/STM32_MCP_Server)

[![license](https://custom-icon-badges.demolab.com/github/license/Orel138/STM32_MCP_Server?logo=law&logoColor=white)](https://github.com/Orel138/STM32_MCP_Server/blob/main/LICENSE "license MIT")
[![issues](https://custom-icon-badges.demolab.com/github/issues-raw/Orel138/STM32_MCP_Server?logo=issue)](https://github.com/Orel138/STM32_MCP_Server/issues "issues")

[![STM32](https://img.shields.io/badge/STM32-message?style=flat&logo=stmicroelectronics&color=%2303234B)](https://st.com "STM32")
[![FreeRTOS](https://img.shields.io/badge/FreeRTOS-message?style=flat&logo=freertos&color=%23000000)](https://freertos.org/ "FreeRTOS")
[![LwIP](https://img.shields.io/badge/LwIP-message?style=flat&color=%2300A1E0)](https://savannah.nongnu.org/projects/lwip/ "LwIP")
[![MCP](https://img.shields.io/badge/MCP-2025--11--25-message?style=flat&color=%23D97757)](https://modelcontextprotocol.io "Model Context Protocol")

</div>

<div align="center">
  <h4>
    <a href="#about">About</a> |
    <a href="#architecture-overview">Architecture</a> |
    <a href="#requirements">Requirements</a> |
    <a href="#installation">Installation</a> |
    <a href="#usage">Usage</a> |
    <a href="#troubleshooting">Troubleshooting</a> |
    <a href="#references">References</a> |
    <a href="#license">License</a>
  </h4>
</div>

<div align="center">
  <sub>Built by
  <a href="https://orel138.github.io">Orel138</a> and
  <a href="https://github.com/orel138/STM32_MCP_Server/graphs/contributors">contributors </a>
</div>
<br>

### An embedded Model Context Protocol server for STM32
This project turns a NUCLEO-H743ZI board into an **MCP server** reachable over Ethernet, so that AI agents (Claude Code, GitHub Copilot in VS Code, llama.cpp...) can call **tools executed by the microcontroller**: read the time, drive a LED, and anything you add next.

## Table of Contents

- [About](#about)
- [Architecture Overview](#architecture-overview)
- [Requirements](#requirements)
- [Installation](#installation)
- [Usage](#usage)
- [Troubleshooting](#troubleshooting)
- [References](#references)
- [Contributing](#contributing)
- [License](#license)

## About

_STM32 MCP Server_ is an embedded implementation of the [Model Context Protocol](https://modelcontextprotocol.io) (MCP, HTTP transport) for the **STM32H743ZI**, built on **FreeRTOS**, **LwIP** and **cJSON**. It is a port to STM32 of an MCP server originally written for ESP32 (ESP-IDF), with the same features.

An agent connects to `http://stm32mcp.local:8123/mcp`, discovers the tools exposed by the board, and calls them on its own when they are useful to answer a prompt.

### Features
- **MCP server over HTTP** (JSON-RPC 2.0): `initialize`, `tools/list`, `tools/call`, `ping` and notifications.
- **Protocol versions** `2025-11-25` (default) and `2025-06-18`. MCP *modern* probes (`server/discover`) are answered with `-32601` so clients fall back to the supported version.
- **Three tools**:

  | Tool            | Arguments                                   | Result                                                        |
  |-----------------|---------------------------------------------|---------------------------------------------------------------|
  | `get_unix_time` | none                                        | Unix timestamp, e.g. `"1790346799"`                           |
  | `get_date_time` | none                                        | Local date and time, e.g. `"Sunday Sep 27 2026 16:00:28"`     |
  | `led_pulse`     | `intensity` (integer 1..99), `count` (integer 1..10) | Pulses the red LED LD3 with a PWM duty cycle of `intensity` % |

- **Time synchronization** with SNTP (`pool.ntp.org`) and local time zone support.
- **Access by name** with mDNS: `stm32mcp.local`, plus a DNS-SD `_http._tcp` service announcement.
- **Security checks** from the MCP specification: `Origin` validation (`403`), CORS headers, `MCP-Protocol-Version` validation (`400`).
- **Serial CLI** (`ps`, `heapstat`, `uptime`...) and logs of every JSON-RPC message received and sent.

### Flexibility and Compatibility
**Board Family Adaptability**: The shared code (`Projects/Common`) has no dependency on the board, apart from the PWM LED handle defined in `main.h`. Porting to another STM32 with Ethernet (such as the NUCLEO-H723ZG) only requires a new application folder.

> [!IMPORTANT]
> **Driver Compatibility**: The HAL drivers, CMSIS Device, LwIP and FreeRTOS are Git submodules. The versions listed in the [Software Bill Of Materials](#software-bill-of-materials) are the ones the project was validated with.

### Alignment with STMicroelectronics' STM32Cube Topology
_STM32 MCP Server_ follows the topology of the official packages provided by STMicroelectronics, known as ["STM32Cube."](https://github.com/STMicroelectronics/STM32Cube_MCU_Overall_Offer)

This means that the project is compatible with various **STM32Cube Firmware Packages** (e.g., [STM32CubeH7](https://github.com/STMicroelectronics/STM32CubeH7)), and that the application can be modified with STM32CubeMX (`MCP_Server.ioc`).

<p align="right"><a href="#readme-top">~~~~~ back to top ~~~~~</a></p>

## Architecture Overview

### High-Level Architecture

```
┌─────────────────────────────────────────────────────────┐
│   AI agent (Claude Code, VS Code + Copilot, llama.cpp)  │
└────────────────────────────┬────────────────────────────┘
                             │ HTTP POST /mcp (JSON-RPC 2.0)
                             │ http://stm32mcp.local:8123/mcp
┌────────────────────────────▼────────────────────────────┐
│  MCP server (mcp_server.c) + cJSON                      │
│  tools: get_unix_time | get_date_time | led_pulse       │
├─────────────────────────────────────────────────────────┤
│  Mini HTTP/1.1 server (http_server.c, netconn API)      │
├─────────────────────────────────────────────────────────┤
│  LwIP: TCP/UDP, DHCP, DNS, SNTP, mDNS, IGMP             │
├─────────────────────────────────────────────────────────┤
│  FreeRTOS kernel                                        │
├─────────────────────────────────────────────────────────┤
│  STM32H7 HAL: ETH (RMII, LAN8742), TIM12 PWM, USART3    │
└─────────────────────────────────────────────────────────┘
```

### Project Structure

```
.
├── Drivers/
│   ├── CMSIS/
│   │   ├── Include/                     # CMSIS Core (copied)
│   │   └── Device/ST/STM32H7xx/         # CMSIS Device H7 (git submodule)
│   ├── STM32H7xx_HAL_Driver/            # HAL drivers (git submodule)
│   └── BSP/Components/lan8742/          # Ethernet PHY driver (git submodule)
│
├── Middlewares/Third_Party/
│   ├── FreeRTOS/kernel/                 # FreeRTOS kernel (git submodule)
│   ├── LwIP/                            # LwIP TCP/IP stack (git submodule)
│   └── cJSON/                           # cJSON parser (git submodule)
│
└── Projects/
    ├── Common/                          # Board independent code
    │   ├── cli/                         # FreeRTOS CLI over USART3 + logging
    │   ├── config/                      # FreeRTOSConfig.h
    │   ├── lwip_port/                   # LwIP port (arch/cc.h, diag/assert)
    │   └── mcp_server/
    │       ├── http_server.c/.h         # HTTP/1.1 server over netconn
    │       ├── mcp_server.c/.h          # MCP JSON-RPC dispatcher and tools
    │       ├── mcp_errorcode.h          # JSON-RPC 2.0 / MCP error codes
    │       ├── mcp_config.h             # User configuration
    │       ├── sys_time.c/.h            # SNTP + newlib time()/localtime_r()
    │       └── mcp_led.c/.h             # PWM LED used by led_pulse
    │
    └── NUCLEO-H743ZI/Applications/MCP_Server/
        ├── CMakeLists.txt               # CMake + Ninja build
        ├── cmake/                       # arm-none-eabi toolchain file
        ├── MCP_Server.ioc               # STM32CubeMX configuration
        ├── Core/                        # main.c, MSP, interrupts, HAL config
        ├── LWIP/App/                    # LwIP init, DHCP client, mDNS responder
        ├── LWIP/Target/                 # ethernetif.c (zero-copy ETH DMA), lwipopts.h
        └── STM32CubeIDE/                # STM32CubeIDE project, startup, linker scripts
```

### Software Bill Of Materials
This Software Bill Of Materials (SBOM) itemizes the software components included in this package, detailing the copyright holder and licensing terms for each.

|   Component   |   Version |   Copyright |   License |
|  ---          |    :-:    |     :-:     |       --: |
|   CMSIS Core  |   5.3 (cmsis_core v5.6.0)   |   ARM Limited |   [Apache License 2.0](https://opensource.org/license/apache-2-0) |
|   CMSIS Device STM32H7   |   v1.10.6   |   ARM Limited, STMicroelectronics |   [Apache License 2.0](https://opensource.org/license/apache-2-0) |
|   Drivers HAL/LL STM32H7   |   v1.11.5   |   STMicroelectronics |   [BSD-3-Clause](https://opensource.org/license/BSD-3-Clause) |
|   BSP Component LAN8742   |   v1.0.4   |   STMicroelectronics |   [BSD-3-Clause](https://opensource.org/license/BSD-3-Clause) |
|   FreeRTOS-Kernel   |   V11.2.0   |   Amazon.com |   [MIT](https://opensource.org/license/MIT) |
|   LwIP   |   2.2.1 (v2.2.1_20250804)   |   Swedish Institute of Computer Science, STMicroelectronics |   [BSD-3-Clause](https://opensource.org/license/BSD-3-Clause) |
|   cJSON   |   v1.7.18   |   Dave Gamble and cJSON contributors |   [MIT](https://opensource.org/license/MIT) |
|   Applications projects   |   0.1.0   |   Amazon.com, STMicroelectronics, Orel138 |   [MIT](https://opensource.org/license/MIT) |

### FreeRTOS Tasks

| Task        | Priority | Role                                                              |
|-------------|:--------:|-------------------------------------------------------------------|
| `EthIf`     | 32       | Ethernet frame reception                                          |
| `tcpip`     | 24       | LwIP core (DHCP, DNS, SNTP, mDNS run in this context)             |
| `EthLink`   | 16       | PHY link monitoring                                               |
| `DHCP`      | 15       | DHCP client, falls back to the static IP `192.168.1.142`          |
| `httpd`     | 12       | HTTP server and MCP processing (one connection at a time)         |
| `cli`       | 10       | Serial console                                                    |
| `MCP`       | 9        | Waits for an IP, syncs the clock, starts the server, then exits   |
| `Heartbeat` | 0        | Blinks LD1                                                        |

### Internal Operation

#### Typical exchange with Claude Code
1. Claude Code first tries MCP *modern* (`server/discover`, version 2026-07-28). The server answers `-32601 Method not found`, or `400 Bad Request` if the `MCP-Protocol-Version: 2026-07-28` header is present.
2. Claude Code falls back to MCP *legacy*: `initialize` with `protocolVersion: "2025-11-25"`. The server answers with the same version, `capabilities.tools` and `serverInfo`. An unsupported version gets the latest supported one, as the specification requires.
3. `notifications/initialized` gets an empty `202 Accepted`.
4. `tools/list` returns the three tools with their `inputSchema` (JSON Schema).
5. When the model decides to, `tools/call` with `{"name":"get_unix_time","arguments":{}}` returns `result.content[0].text = "1790346799"`, which the model then converts into a human readable date.

#### HTTP server (`http_server.c`)
ESP-IDF provides `esp_http_server`; LwIP has no equivalent for this use case (`apps/http` serves static files). A minimal HTTP/1.1 server was written on top of the LwIP **netconn** API. It exposes the same functions as `esp_http_server` (`httpd_req_recv()`, `httpd_req_get_hdr_value_str()`, `httpd_resp_set_status()`, `httpd_resp_set_hdr()`, `httpd_resp_send()`...), which keeps `mcp_server.c` close to the original ESP32 code.

- One connection is served at a time and closed after the response (`Connection: close`). MCP clients simply open a new connection for each request.
- 2 KB receive buffer for headers and body. The JSON body is limited to 1023 bytes; larger requests get `-32600 Request too large`.
- Bodies split across several TCP segments are reassembled (`httpd_req_recv()` loop with 3 retries on timeout).
- `400`, `404`, `405` and `431` responses are generated automatically. `GET /mcp` (SSE stream) is answered with `405`.

#### HTTP routes and JSON-RPC errors

| Route    | Method    | Role                                                       |
|----------|-----------|------------------------------------------------------------|
| `/mcp`   | `POST`    | MCP endpoint (JSON-RPC 2.0)                                |
| `/mcp`   | `OPTIONS` | CORS preflight (needed by the llama.cpp web UI)            |
| `/hello` | `GET`     | Simple connectivity test                                   |

Error codes are defined in `mcp_errorcode.h`: `-32700` invalid JSON, `-32600` invalid or oversized request, `-32601` unknown method, `-32602` invalid parameters or unknown tool, `-32603` internal error, and `-32010` (application code) when the clock is not synchronized yet.

#### cJSON
- Official **cJSON 1.7.18** sources, unmodified.
- `cJSON_InitHooks()` redirects every allocation to the thread-safe FreeRTOS heap (`pvPortMalloc()`/`vPortFree()`) instead of the newlib `malloc()`. Strings produced by `cJSON_Print*()` are therefore released with `cJSON_free()`.
- The tools list is a JSON template (`TOOLS_LIST_TEMPLATE`) parsed by `cJSON_Parse()`, where only the `id` is replaced.

#### Time (`sys_time.c`)
- The LwIP SNTP client (`apps/sntp`, poll mode, DNS resolution of `pool.ntp.org`) calls `sys_time_set()` through the `SNTP_SET_SYSTEM_TIME_US` macro of `lwipopts.h`, and resynchronizes every hour.
- Between two synchronizations, the clock runs on the FreeRTOS tick, extended to 64 bits with the kernel overflow counter.
- `sys_time.c` provides `_gettimeofday()`, so the standard newlib functions `time()`, `gettimeofday()`, `localtime_r()` and `strftime()` work as on ESP32. The time zone is set with `setenv("TZ", ...)` and `tzset()`.

#### mDNS
- `LWIP/App/lwip.c` (`prvMdnsInit()`) calls `mdns_resp_init()`, `mdns_resp_add_netif()` and `mdns_resp_add_service()` (service `_http._tcp`, port 8123, TXT `path=/mcp`).
- `lwipopts.h` enables `LWIP_MDNS_RESPONDER`, `LWIP_IGMP` and `LWIP_NETIF_EXT_STATUS_CALLBACK`; the latter restarts the mDNS announcement when DHCP assigns the address.
- `ethernetif.c` lets multicast frames through the MAC filter (`PassAllMulticast`).

#### Differences with the ESP32 version

| Topic                     | ESP32                                  | STM32 (this project)                                       |
|---------------------------|----------------------------------------|------------------------------------------------------------|
| Network                   | Wi-Fi                                  | Ethernet + DHCP (static IP fallback)                       |
| HTTP server               | `esp_http_server`                      | `http_server.c` (LwIP netconn), compatible API             |
| Configuration             | `Kconfig` / `menuconfig`               | `mcp_config.h`                                             |
| `led_pulse` LED           | WS2812 through RMT                     | LD3 driven by TIM12_CH1 PWM                                |
| No SNTP answer at boot    | `abort()` (reboot)                     | Server starts anyway; time tools return `-32010` until synchronized |
| cJSON allocations         | libc `malloc()`                        | FreeRTOS heap (`cJSON_InitHooks()`)                        |

> [!NOTE]
> The ESP32 code dereferences a `NULL` pointer in `led_pulse` when `intensity` or `count` is missing. Here the validation (`get_int_in_range()`) checks the type first, and a missing argument returns `-32602`.

<p align="right"><a href="#readme-top">~~~~~ back to top ~~~~~</a></p>

## Requirements

### Boards available
- STM32H7
  - [NUCLEO-H743ZI](https://www.st.com/en/evaluation-tools/nucleo-h743zi.html) (STM32H743ZIT6, Cortex-M7 at 400 MHz, LAN8742A PHY in RMII)

| Resource     | Pin                                           | Usage                                                    |
|--------------|-----------------------------------------------|----------------------------------------------------------|
| LD1 (green)  | PB0                                           | Heartbeat (1 Hz)                                         |
| LD3 (red)    | PB14                                          | TIM12_CH1, 1 kHz PWM, used by `led_pulse`                |
| USART3       | PD8 / PD9                                     | CLI and logs (ST-LINK virtual COM port, 115200 8N1)      |
| ETH RMII     | PA1, PA2, PA7, PB13, PC1, PC4, PC5, PG11, PG13 | Ethernet                                                |

### Network
- An Ethernet cable connected to a network with a **DHCP** server.
- Internet access for SNTP (`pool.ntp.org`).
- The host running the AI agent must be on the **same local network** (same subnet for mDNS).

### Development toolchains and compilers

Before you begin, ensure you have the following software installed on your computer:

- [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) (`arm-none-eabi-gcc`), tested with 15.2.Rel1
- CMake >= 3.22 and Ninja
- STM32CubeProgrammer (or STM32CubeIDE) to flash the board
- Optional: STM32CubeIDE, STM32CubeMX 6.16.1
- An MCP client: [Claude Code](https://docs.claude.com/en/docs/claude-code/overview) or [VS Code](https://code.visualstudio.com/) with GitHub Copilot

<p align="right"><a href="#readme-top">~~~~~ back to top ~~~~~</a></p>

## Installation

To install STM32 MCP Server, follow these steps:

1. Clone the repository with its submodules
   ```bash
   git clone --recurse-submodules https://github.com/Orel138/STM32_MCP_Server.git
   ```
2. Navigate to the project directory
   ```bash
   cd STM32_MCP_Server
   ```
3. If the repository was cloned without `--recurse-submodules`, run the following command
   ```bash
   git submodule update --init
   ```

> [!NOTE]
> To reproduce the validated configuration, check out the versions listed in the [SBOM](#software-bill-of-materials) in each submodule:
> ```bash
> git -C Drivers/CMSIS/Device/ST/STM32H7xx       checkout v1.10.6
> git -C Drivers/STM32H7xx_HAL_Driver            checkout v1.11.5
> git -C Drivers/BSP/Components/lan8742          checkout v1.0.4
> git -C Middlewares/Third_Party/FreeRTOS/kernel checkout V11.2.0
> git -C Middlewares/Third_Party/LwIP            checkout v2.2.1_20250804
> git -C Middlewares/Third_Party/cJSON           checkout v1.7.18
> ```
> LwIP **2.2.x** is required (mDNS API and FreeRTOS port location). The `master` branch of `stm32_mw_lwip` is still based on LwIP 2.1.2 and does not build.

### Configuration

All the settings are in `Projects/Common/mcp_server/mcp_config.h`:

| Macro                          | Default                         | Role                                                     |
|--------------------------------|---------------------------------|----------------------------------------------------------|
| `MCP_HOSTNAME`                 | `"stm32mcp"`                    | Host name sent with DHCP and announced by mDNS           |
| `MCP_MDNS_INSTANCE`            | `"STM32 MCP Server"`            | DNS-SD instance name of the `_http._tcp` service         |
| `MCP_SERVER_PORT`              | `8123`                          | TCP port of the server                                   |
| `MCP_SERVER_NAME` / `_VERSION` | `"stm32h7-mcp"` / `"0.1.0"`     | `serverInfo` returned by `initialize`                    |
| `MCP_ALLOWED_ORIGIN`           | `"http://localhost:8080"`       | Only browser origin accepted (e.g. llama.cpp web UI)     |
| `MCP_SNTP_SERVER`              | `"pool.ntp.org"`                | Time server                                              |
| `MCP_LOCAL_TIMEZONE`           | `"CET-1CEST,M3.5.0,M10.5.0/3"`  | Time zone (libc `TZ` variable, here Europe/Paris)        |
| `MCP_SNTP_SYNC_TIMEOUT_MS`     | `30000`                         | Maximum wait for the first SNTP answer                   |
| `MCP_JSON_DEBUG`               | `1`                             | Logs every JSON object received and sent                 |

The static fallback IP address (used when no DHCP server answers) is defined in `LWIP/App/lwip.h`. In that case the gateway is also used as DNS server.

### Build and Flash

#### Using Command Line (CMake + Ninja)

```bash
cd Projects/NUCLEO-H743ZI/Applications/MCP_Server
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

The build produces `build/MCP_Server.elf`, `build/MCP_Server.bin` and `build/MCP_Server.map`. Use `-DCMAKE_BUILD_TYPE=Release` for an optimized (`-Os`) build.

| Config  | FLASH              | RAM_D1 (AXI SRAM)  | RAM_D2 (LwIP, ETH DMA) |
|---------|--------------------|--------------------|------------------------|
| Debug   | 240 KB (11.5 %)    | 150 KB (28.6 %)    | 13 KB (4.4 %)          |
| Release | 150 KB (7.1 %)     | 150 KB (28.6 %)    | 13 KB (4.4 %)          |

Flash with STM32CubeProgrammer:
```bash
STM32_Programmer_CLI -c port=SWD -w build/MCP_Server.elf -v -rst
```
You can also drag and drop `build/MCP_Server.bin` onto the `NOD_H743ZI` USB drive created by the ST-LINK.

#### Using STM32CubeIDE

1. Open STM32CubeIDE
2. Import the project:
   - File → Import → General → Existing Projects into Workspace
   - Select `Projects/NUCLEO-H743ZI/Applications/MCP_Server/STM32CubeIDE`
   - Click Finish
3. Build the project (Project → Build Project, or Ctrl+B)
4. Connect the NUCLEO-H743ZI board via USB
5. Flash and run (Run → Run, or F11)

<p align="right"><a href="#readme-top">~~~~~ back to top ~~~~~</a></p>

## Usage

### Startup and Serial Console

1. **Connect the board** to the network with an Ethernet cable.
2. **Open the ST-LINK virtual COM port** at **115200 baud, 8N1** (PuTTY, Tera Term, Minicom...).
3. **Power on or reset the board** and wait for the startup sequence:

```
<INF> ... HW Init Complete
<INF> ... Starting LwIP
<INF> ... mDNS responder started: stm32mcp.local
<INF> ... Looking for a DHCP server...
<INF> ... IP address assigned by DHCP: 192.168.1.37
<INF> ... Syncing time from pool.ntp.org...
<INF> ... NTP update. Time set to: Sep 27 2026 14:00:28 UTC (1790517628)
<INF> ... Server started: http://192.168.1.37:8123/mcp (or http://stm32mcp.local:8123/mcp)
```

The URL to give to the MCP client is either the one with the IP address, or `http://stm32mcp.local:8123/mcp`.

With `MCP_JSON_DEBUG` set to 1, every request produces `GET:` (received object) and `SEND:` (sent object) log entries. The CLI provides `help`, `ps`, `heapstat`, `uptime`, `kill`, `killall`, `reset`, `assert` and `clear`.

#### Access by name with mDNS

The board runs the LwIP **mDNS** responder. It answers to **`stm32mcp.local`** and announces a DNS-SD `_http._tcp` service on port 8123 with the TXT record `path=/mcp`, so the IP address is no longer needed:

```
http://stm32mcp.local:8123/mcp
```

1. **On the board**, nothing to do: mDNS is enabled by default. To change the name, edit `MCP_HOSTNAME` in `mcp_config.h` and rebuild.
2. **On the host**, an mDNS resolver is required (the `.local` suffix is mandatory):
   - **Windows 10 (1803+) and 11**: built in.
   - **macOS**: built in (Bonjour).
   - **Linux**: `avahi-daemon` and `libnss-mdns` (installed by default on Ubuntu and Fedora).
   - **WSL2**: multicast does not cross the default NAT. Use the IP address, or the WSL `mirrored` networking mode.
3. The host and the board must be on the **same subnet** (mDNS is not routed), and the firewall must allow multicast UDP 5353 (`224.0.0.251`).

Check the resolution:
```bash
ping stm32mcp.local
curl http://stm32mcp.local:8123/hello

# Optional: service discovery
dns-sd -B _http._tcp          # macOS, or Windows with Bonjour
avahi-browse -rt _http._tcp   # Linux
```

> [!TIP]
> The short name `stm32mcp` (without `.local`) does not use mDNS. It only works if your router registers DHCP host names in its DNS; the board does send its name in the DHCP request.

### Testing without AI (curl)

Replace `stm32mcp.local` with the board IP address if needed. With PowerShell, use `curl.exe` (not the `curl` alias) or `Invoke-RestMethod`.

```bash
# Handshake
curl -s http://stm32mcp.local:8123/mcp -H "Content-Type: application/json" \
  -d '{"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"curl","version":"1"}}}'

# Tools list
curl -s http://stm32mcp.local:8123/mcp -H "Content-Type: application/json" \
  -d '{"jsonrpc":"2.0","id":1,"method":"tools/list"}'

# Unix time
curl -s http://stm32mcp.local:8123/mcp -H "Content-Type: application/json" \
  -d '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"get_unix_time","arguments":{}}}'

# 3 pulses at 50 % on LD3
curl -s http://stm32mcp.local:8123/mcp -H "Content-Type: application/json" \
  -d '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"led_pulse","arguments":{"intensity":50,"count":3}}}'
```

```powershell
$body = '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"get_date_time","arguments":{}}}'
Invoke-RestMethod -Uri http://stm32mcp.local:8123/mcp -Method Post -ContentType 'application/json' -Body $body | ConvertTo-Json -Depth 5
```

The official **MCP Inspector** (`npx @modelcontextprotocol/inspector`) can also connect in *Streamable HTTP* mode to `http://stm32mcp.local:8123/mcp` and call the tools manually.

### Configuring an MCP Client

No code is needed on the host: the MCP client is built into the agent (the *harness*). You only declare the server URL with the **HTTP** (*Streamable HTTP*) transport.

#### Claude Code (CLI or VS Code extension)

Command line:
```bash
# "user" scope: available in all your projects
claude mcp add --scope user --transport http stm32-mcp http://stm32mcp.local:8123/mcp

# Check
claude mcp list
#   stm32-mcp: http://stm32mcp.local:8123/mcp (HTTP) - ✓ Connected
```
Available scopes: `local` (default, you and this project), `project` (written to `.mcp.json`, shareable through git) and `user` (all your projects). Remove the server with `claude mcp remove stm32-mcp`.

Or a `.mcp.json` file at the root of your project (equivalent to `--scope project`):
```json
{
  "mcpServers": {
    "stm32-mcp": {
      "type": "http",
      "url": "http://stm32mcp.local:8123/mcp"
    }
  }
}
```

Start `claude`, then `/mcp` shows the server status and its three tools. Example prompts:
- "Use the stm32-mcp MCP server to tell me what time it is."
- "Make the board LED blink 5 times at 30 % intensity."

> [!TIP]
> For time questions, explicitly mention the MCP server, otherwise Claude Code may simply run the `date` command of the host. Claude Code asks for permission on each tool call; to allow it permanently, choose *"Yes, and don't ask again"* or add `mcp__stm32-mcp` to `permissions.allow` in `.claude/settings.json`.

The **Claude Code extension for VS Code** uses the same configuration as the CLI.

#### VS Code with GitHub Copilot (Agent mode)

MCP tools are only available in Copilot Chat **Agent mode**. For Copilot Business/Enterprise accounts, the administrator must enable the *"MCP servers in Copilot"* policy.

Workspace configuration in `.vscode/mcp.json`:
```json
{
  "servers": {
    "stm32-mcp": {
      "type": "http",
      "url": "http://stm32mcp.local:8123/mcp"
    }
  }
}
```

> [!IMPORTANT]
> The root key is `servers` in VS Code, but `mcpServers` in Claude Code.

Or with the command palette: `Ctrl+Shift+P` → **MCP: Add Server** → **HTTP** → enter the URL → name the server → *Workspace* or *Global* (user configuration, opened with **MCP: Open User Configuration**).

Then:
1. Click **Start** above the server in `mcp.json`, or use **MCP: List Servers** → `stm32-mcp` → *Start Server*. The output (*Output* → `MCP: stm32-mcp`) shows the handshake and the discovery of the three tools.
2. Open Copilot Chat (`Ctrl+Alt+I`) and select **Agent** mode.
3. The **tools** icon lists `get_unix_time`, `get_date_time` and `led_pulse`, which can be enabled or disabled.
4. Ask for example "What time is it according to the STM32 board?", or reference a tool explicitly with `#get_date_time`.
5. Copilot asks for confirmation before each tool call (*Continue*, or *Allow* for the session or workspace).

#### Other clients
- **GitHub Copilot in JetBrains IDEs, Visual Studio, Eclipse**: same principle (HTTP server and URL in the IDE `mcp.json`), in Agent mode.
- **Copilot coding agent (github.com)**: runs in the GitHub cloud and **cannot** reach a board on your local network.
- **llama.cpp web UI (`llama-server`)**: this is why the `OPTIONS /mcp` route and CORS exist. Set the UI URL in `MCP_ALLOWED_ORIGIN`.

> [!CAUTION]
> The server has **no authentication** and uses plain HTTP: any machine on the local network can call the tools. Do not expose it to the Internet, and keep this in mind before adding tools that drive actuators.

<p align="right"><a href="#readme-top">~~~~~ back to top ~~~~~</a></p>

## Troubleshooting

| Symptom                                        | Hint                                                                         |
|------------------------------------------------|------------------------------------------------------------------------------|
| CMake: `Cannot find source file ... mdns_domain.c` | The LwIP submodule is not on a 2.2.x version: `git -C Middlewares/Third_Party/LwIP checkout v2.2.1_20250804`. |
| No IP, `DHCP timeout, static IP address`       | No DHCP server: adapt the static IP in `LWIP/App/lwip.h`.                    |
| `Timeout! Failed to update system time`        | No Internet or DNS access. Time tools return `-32010` until the clock is synchronized (automatic retry). |
| `stm32mcp.local` cannot be resolved            | Check the `mDNS responder started` log, the subnet, the firewall (UDP 5353), or use the IP address. |
| `claude mcp list`: *Failed to connect*         | Check the address, port 8123 and the firewall, then test with `curl .../hello`. |
| `403 Forbidden`                                | The client sends a non authorized `Origin`: set `MCP_ALLOWED_ORIGIN`.        |
| Tools missing in Copilot                       | Switch to **Agent** mode, start the server (*MCP: List Servers*), check the organization MCP policy. |
| Slow answer with `led_pulse`                   | Expected: the response is sent after the pulses (up to 10 x 400 ms).         |

<p align="right"><a href="#readme-top">~~~~~ back to top ~~~~~</a></p>

## References

### Model Context Protocol
- [MCP Specification 2025-11-25](https://modelcontextprotocol.io/specification/2025-11-25)
- [MCP Versioning](https://modelcontextprotocol.io/specification/2026-07-28/basic/versioning)
- [MCP Inspector](https://github.com/modelcontextprotocol/inspector)
- [Claude Code MCP documentation](https://docs.claude.com/en/docs/claude-code/mcp)
- [VS Code MCP servers documentation](https://code.visualstudio.com/docs/copilot/chat/mcp-servers)

### Official STMicroelectronics Repositories
- [STM32Cube MCU Packages](https://github.com/STMicroelectronics/STM32Cube_MCU_Overall_Offer)
- [STM32H7xx HAL Driver](https://github.com/STMicroelectronics/stm32h7xx_hal_driver)
- [CMSIS Device H7](https://github.com/STMicroelectronics/cmsis_device_h7)
- [LAN8742 Component](https://github.com/STMicroelectronics/stm32-lan8742)
- [LwIP for STM32](https://github.com/STMicroelectronics/stm32_mw_lwip)

### Third-Party Components
- [FreeRTOS Kernel](https://github.com/FreeRTOS/FreeRTOS-Kernel)
- [cJSON](https://github.com/DaveGamble/cJSON)
- [LwIP Documentation](https://savannah.nongnu.org/projects/lwip/)

### Documentation
- [STM32H743ZI Datasheet](https://www.st.com/resource/en/datasheet/stm32h743zi.pdf)
- [NUCLEO-H743ZI Board User Manual](https://www.st.com/resource/en/user_manual/um2407-stm32h7-nucleo144-board-stmicroelectronics.pdf)
- [STM32 Wiki](https://wiki.st.com/stm32mcu/)

<p align="right"><a href="#readme-top">~~~~~ back to top ~~~~~</a></p>

## Contributing

We welcome your contributions to _STM32 MCP Server_.

To contribute:
1. Fork the repository.
2. Create a new branch: `git checkout -b feature/your-feature-name`.
3. Make your changes and commit them: `git commit -m 'Add some feature'`.
4. Push to the branch: `git push origin feature/your-feature-name`.
5. Create a pull request.

### Adding a New Tool

1. Describe the tool (name, description, `inputSchema`) in `TOOLS_LIST_TEMPLATE` (`mcp_server.c`).
2. Add a `tool_xxx()` function and dispatch it from `handle_tools_call()`.
3. Validate every argument (type and range) before using it, and return `-32602` on invalid input.
4. Test with `curl` or the MCP Inspector, then with an agent.

<p align="right"><a href="#readme-top">~~~~~ back to top ~~~~~</a></p>

## License

_STM32 MCP Server_ is released under the [MIT license](/LICENSE) © [Orel138](https://github.com/Orel138).

Third-party components keep their own licenses, listed in the [Software Bill Of Materials](#software-bill-of-materials).

<p align="right"><a href="#readme-top">~~~~~ back to top ~~~~~</a></p>

> [!TIP]
> I trust you'll find this project enjoyable. Should you appreciate the project, bestowing a small ⭐ on it is a meaningful gesture, signifying: **My efforts are recognized.** Your support would be greatly valued. _Many thanks!_
