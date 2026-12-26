set_project("Frtos_Control")
set_version("1.0.0")

add_rules("mode.debug", "mode.release")
add_rules("plugin.compile_commands.autoupdate", {outputdir = "."})

-- Default to bare-metal ARM Cortex-M4 cross compilation
set_defaultplat("cross")
set_defaultarchs("cortex-m4")

toolchain("arm-none-eabi")
    set_kind("standalone")
    set_toolset("cc", "arm-none-eabi-gcc")
    set_toolset("cxx", "arm-none-eabi-g++")
    set_toolset("as", "arm-none-eabi-gcc")
    set_toolset("ld", "arm-none-eabi-gcc")
    set_toolset("ar", "arm-none-eabi-ar")
    set_toolset("ranlib", "arm-none-eabi-ranlib")
    set_toolset("strip", "arm-none-eabi-strip")
    set_toolset("objcopy", "arm-none-eabi-objcopy")
    set_toolset("objdump", "arm-none-eabi-objdump")
    on_check(function (toolchain)
        return import("lib.detect.find_tool")("gcc", {program = "arm-none-eabi-gcc"})
    end)
toolchain_end()

set_toolchains("arm-none-eabi")

option("log_backend")
    set_default("rtt")
    set_values("rtt", "uart", "both")
    set_showmenu(true)
    set_description("Log output via RTT, UART or both")
option_end()

option("ram_demo")
    set_default(false)
    set_showmenu(true)
    set_description("Debug only: press SW1 to test FreeRTOS heap exhaustion")
option_end()

option("fpga_wave")
    set_default(false)
    set_showmenu(true)
    set_description("Harmonic demo with SPI0 FPGA input")
option_end()

option("harmonic_demo")
    set_default(false)
    set_showmenu(true)
    set_description("SW1 toggles a simulated fifth harmonic")
option_end()

target("Frtos_Control")
    if has_config("fpga_wave") then
        add_defines("FPGA_WAVE")
        add_files("HarmonicDemo/fpga.c")
        set_targetdir("build/fpga-wave/" .. get_config("mode"))
    elseif has_config("harmonic_demo") then
        set_targetdir("build/harmonic-demo/" .. get_config("mode"))
    elseif has_config("ram_demo") and is_mode("debug") then
        add_defines("RAM_DEMO")
        set_targetdir("build/ram-demo")
    end
    set_kind("binary")
    set_extension(".elf")
    set_languages("gnu11")

    -- Keep explicit ARM bare-metal flags untouched
    set_policy("check.auto_ignore_flags", false)
    set_policy("check.auto_map_flags", false)

    -- Keep debug symbols in ELF for GDB/OpenOCD (.hex/.bin remain unbloated)
    set_symbols("debug")
    set_strip("none")

    -- GD32F303CBT6: GD32F30X_HD (128KB Flash, 32KB RAM, Cortex-M4F)
    add_defines(
        "GD32F30X_HD",
        "USE_STDPERIPH_DRIVER"
    )

    -- Include directories
    add_includedirs(
        "User",
        "BSP",
        "Log",
        "Firmware/CMSIS",
        "Firmware/CMSIS/GD/GD32F30x/Include",
        "Firmware/GD32F30x_standard_peripheral/Include",
        -- FreeRtos
        "Middlewares/FreeRTOS/include",
        "Middlewares/FreeRTOS/portable/GCC/ARM_CM4F"
    )

    -- Source files
    add_files(
        "User/*.c",
        "BSP/BSP.c",
        "Log/log.c",
        "Firmware/CMSIS/GD/GD32F30x/Source/system_gd32f30x.c",
        "Firmware/CMSIS/GD/GD32F30x/Source/GCC/startup_gd32f30x_hd.S",
        "Firmware/CMSIS/GD/GD32F30x/Source/GCC/newlib/syscalls.c",
        "Firmware/GD32F30x_standard_peripheral/Source/*.c",
        --Free Rtos
        "Middlewares/FreeRTOS/tasks.c",
        "Middlewares/FreeRTOS/queue.c",
        "Middlewares/FreeRTOS/list.c",
        "Middlewares/FreeRTOS/timers.c",
        "Middlewares/FreeRTOS/event_groups.c",
        "Middlewares/FreeRTOS/stream_buffer.c",
        "Middlewares/FreeRTOS/portable/GCC/ARM_CM4F/port.c",
        "Middlewares/FreeRTOS/portable/MemMang/heap_4.c"
    )

    local backend = get_config("log_backend")
    if backend == "uart" or backend == "both" then
        add_defines("LOG_BACKEND_UART")
    end
    if backend == "rtt" or backend == "both" then
        add_defines("LOG_BACKEND_RTT")
        add_includedirs("Middlewares/SEGGER_RTT/RTT")
        add_files("Middlewares/SEGGER_RTT/RTT/SEGGER_RTT.c")
    end
    if has_config("harmonic_demo") or has_config("fpga_wave") then
        remove_files("User/main.c")
        add_files("HarmonicDemo/main.c", "HarmonicDemo/meter.c", "HarmonicDemo/params.c", "HarmonicDemo/storage.c")
        add_syslinks("m")
    end

    -- Common Cortex-M4F flags
    local mcu_flags = {
        "-mcpu=cortex-m4",
        "-mthumb",
        "-mfpu=fpv4-sp-d16",
        "-mfloat-abi=hard"
    }

    add_cflags(
        mcu_flags,
        "-ffunction-sections",
        "-fdata-sections",
        "-fsigned-char",
        "-fmessage-length=0",
        "-Wall",
        {force = true}
    )

    add_asflags(
        mcu_flags,
        "-x", "assembler-with-cpp",
        {force = true}
    )

    -- Mode-specific optimization
    if is_mode("debug") then
        add_defines("LOG_ENABLE_DEBUG")
        set_optimize("none")
        add_cflags("-g3", {force = true})
        add_asflags("-g3", {force = true})
    else
        set_optimize("smallest")
    end

    local ld_script = path.join(os.scriptdir(), "Firmware/CMSIS/GD/GD32F30x/Source/GCC/Ld/gd32f303xB_flash.ld")

    add_ldflags(
        mcu_flags,
        "--specs=nano.specs",
        "--specs=nosys.specs",
        "-T" .. ld_script,
        "-Wl,--gc-sections",
        "-Wl,--no-warn-rwx-segments",
        "-Wl,--print-memory-usage",
        {force = true}
    )

    on_config(function (target)
        local mapfile = path.join(target:targetdir(), target:basename() .. ".map")
        target:add("ldflags", "-Wl,-Map=" .. mapfile, {force = true})
        target:data_add("linkdepfiles", ld_script)
    end)

    before_build(function (target)
        import("core.project.config")
        local version = os.iorunv("arm-none-eabi-gcc", {"-dumpfullversion"})
        print("\n[%s]  %s  |  %s  |  %d source files", target:name(),
              config.mode(), target:arch(), #target:sourcefiles())
        print("  GD32F303CBT6  |  GCC %s  |  %s", version:trim(), target:get("optimize"))
        print("  Linker script  %s", path.filename(ld_script))
    end)

    after_build(function (target)
        local elffile = target:targetfile()
        local basepath = path.join(target:targetdir(), target:basename())
        local hexfile = basepath .. ".hex"
        local binfile = basepath .. ".bin"

        os.execv("arm-none-eabi-objcopy", {"-O", "ihex", elffile, hexfile})
        os.execv("arm-none-eabi-objcopy", {"-O", "binary", elffile, binfile})

        local sizes = os.iorunv("arm-none-eabi-size", {"--format=berkeley", elffile})
        local code, data, bss = sizes:match("%s*(%d+)%s+(%d+)%s+(%d+)")
        print("\nFirmware memory estimate")
        if code then
            print("  text %s B  |  data %s B  |  bss %s B", code, data, bss)
            local function usage(name, used, total)
                print("  %-5s  %6d / %6d B  %6.2f%%  %6d B remaining",
                      name, used, total, used * 100 / total, total - used)
            end
            usage("Flash", tonumber(code) + tonumber(data), 124 * 1024)
            usage("RAM", tonumber(data) + tonumber(bss), 32 * 1024)
        else
            print(sizes)
        end
        print("\nBuild outputs")
        for _, file in ipairs({elffile, hexfile, binfile, basepath .. ".map"}) do
            if os.isfile(file) then
                print("  %8d B  %s", os.filesize(file), file)
            end
        end
    end)
target_end()

task("flash")
    set_category("plugin")
    set_menu {
        usage = "xmake flash",
        description = "Build and flash firmware to GD32F303CBT6 via OpenOCD (CMSIS-DAP)",
        options = {}
    }
    on_run(function ()
        import("core.base.task")
        import("core.project.config")
        import("core.project.project")

        task.run("build")
        config.load()

        local target = project.target("Frtos_Control")
        local elffile = target:targetfile()
        local cfgfile = path.join(os.projectdir(), "openocd.cfg")

        os.execv("openocd", {
            "-f", cfgfile,
            "-c", string.format("program %s verify reset exit", elffile)
        })
    end)
task_end()

task("erase")
    set_category("plugin")
    set_menu {
        usage = "xmake erase",
        description = "Mass erase GD32F303CBT6 flash via OpenOCD",
        options = {}
    }
    on_run(function ()
        local cfgfile = path.join(os.projectdir(), "openocd.cfg")
        os.execv("openocd", {
            "-f", cfgfile,
            "-c", "init",
            "-c", "reset halt",
            "-c", "stm32f1x mass_erase 0",
            "-c", "exit"
        })
    end)
task_end()

task("openocd")
    set_category("plugin")
    set_menu {
        usage = "xmake openocd",
        description = "Start OpenOCD GDB server (:3333) for IDE or external GDB",
        options = {}
    }
    on_run(function ()
        local cfgfile = path.join(os.projectdir(), "openocd.cfg")
        os.execv("openocd", {"-f", cfgfile})
    end)
task_end()

task("gdb")
    set_category("plugin")
    set_menu {
        usage = "xmake gdb",
        description = "Start arm-none-eabi-gdb connected to GD32F303CBT6 via OpenOCD",
        options = {}
    }
    on_run(function ()
        import("core.base.task")
        import("core.project.config")
        import("core.project.project")

        task.run("build")
        config.load()

        local target = project.target("Frtos_Control")
        local elffile = target:targetfile()
        local cfgfile = path.join(os.projectdir(), "openocd.cfg")

        os.execv("arm-none-eabi-gdb", {
            elffile,
            "-ex", string.format("target extended-remote | openocd -c 'gdb_port pipe; log_output /dev/null' -f %s", cfgfile),
            "-ex", "monitor reset halt"
        })
    end)
task_end()

task("monitor")
    set_category("plugin")
    set_menu {
        usage = "xmake monitor [options]",
        description = "Open serial monitor for GD32F303CBT6 (default: auto /dev/ttyACM*, 115200)",
        options = {
            {'p', "port", "kv", nil, "Serial port device (default: auto-detect /dev/ttyACM* or /dev/ttyUSB*)"},
            {'b', "baud", "kv", "115200", "Baud rate"},
            {'f', "flash", "k", nil, "Build and flash firmware before opening serial monitor"}
        }
    }
    on_run(function ()
        import("core.base.option")
        import("core.base.task")
        import("lib.detect.find_program")

        if option.get("flash") then
            task.run("flash")
        end

        local port = option.get("port")
        if not port then
            local candidates = table.join(os.files("/dev/ttyACM*"), os.files("/dev/ttyUSB*"))
            table.sort(candidates)
            port = candidates[1]
        end
        if not port or not os.exists(port) then
            raise("No serial port found (/dev/ttyACM* or /dev/ttyUSB*). Specify one with: xmake monitor -p /dev/ttyACM0")
        end

        local baud = option.get("baud") or "115200"
        -- picocom 不支持 --version，改用 --help 检测，忽略上次探测失败的缓存。
        local picocom = find_program("picocom", {check = "--help", force = true})
        local tio = not picocom and find_program("tio", {check = "--help", force = true})

        if picocom then
            print(string.format("Opening %s @ %s bps via picocom (exit: Ctrl+A then Ctrl+X)...", port, baud))
            os.execv(picocom, {"-b", baud, port})
        elseif tio then
            print(string.format("Opening %s @ %s bps via tio (exit: Ctrl+T then Q)...", port, baud))
            os.execv(tio, {"-b", baud, port})
        else
            local python = find_program("python3", {check = {"-c", "import serial.tools.miniterm"}, force = true, cachekey = "pyserial"})
            if not python then
                raise("No serial monitor available. Install picocom, tio or python-pyserial.")
            end
            print(string.format("Opening %s @ %s bps via pyserial miniterm (exit: Ctrl+])...", port, baud))
            os.execv(python, {"-m", "serial.tools.miniterm", port, baud})
        end
    end)
task_end()

task("rtt")
    set_category("plugin")

    set_menu {
        usage = "xmake rtt",
        description = "Build, flash and monitor RTT via probe-rs",
        options = {}
    }

    on_run(function ()
        import("core.base.task")
        import("core.project.config")
        import("core.project.project")

        config.load()
        if config.get("log_backend") == "uart" then
            raise("RTT disabled. Run xmake f --log_backend=rtt or --log_backend=both first.")
        end
        task.run("build")

        local target = project.target("Frtos_Control")
        local elffile = target:targetfile()

        os.execv("probe-rs", {
            "run",
            "--chip", "GD32F303CB",
            "--protocol", "swd",
            "--speed", "2000",
            elffile
        })
    end)
task_end()
