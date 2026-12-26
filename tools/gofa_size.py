"""Link the test image against the pinned ESP32 SDK, without editing SDK files."""
from pathlib import Path
import re
import subprocess

Import("env", "projenv")
import sys
sys.path.insert(0, str(Path(env.subst("$PROJECT_DIR")) / "tools"))
from gofa_fonts import generate

# Subset of the ESP-IDF 5.5.5 components/freertos/linker.lf allowlist for
# FREERTOS_PLACE_FUNCTIONS_INTO_FLASH. Keep all interrupt paths in IRAM.
FLASH = {
    "tasks": """prvAddNewTaskToReadyList vTaskDelete vTaskDelay eTaskGetState
        uxTaskPriorityGet vTaskPrioritySet vTaskSuspend vTaskResume vTaskStartScheduler
        uxTaskGetNumberOfTasks pcTaskGetName xTaskGetHandle xTaskGetIdleTaskHandle
        xTaskAbortDelay vTaskPlaceOnEventList vTaskPlaceOnUnorderedEventList
        vTaskPlaceOnEventListRestricted vTaskRemoveFromUnorderedEventList
        vTaskSetTimeOutState xTaskCheckForTimeOut prvIdleTask uxTaskGetStackHighWaterMark
        prvDeleteTCB xTaskPriorityInherit xTaskPriorityDisinherit vTaskPriorityDisinheritAfterTimeout
        uxTaskResetEventItemValue pvTaskIncrementMutexHeldCount ulTaskGenericNotifyTake
        xTaskGenericNotifyWait xTaskGenericNotify xTaskGenericNotifyStateClear
        ulTaskGenericNotifyValueClear prvAddCurrentTaskToDelayedList""",
    "event_groups": """xEventGroupCreateStatic xEventGroupCreate xEventGroupWaitBits
        xEventGroupClearBits xEventGroupSetBits vEventGroupDelete""",
    "queue": """xQueueGenericReset xQueueGenericCreateStatic xQueueGenericGetStaticBuffers
        xQueueGenericCreate prvInitialiseNewQueue prvInitialiseMutex xQueueCreateMutex
        xQueueCreateMutexStatic xQueueGetMutexHolder xQueueGiveMutexRecursive
        xQueueTakeMutexRecursive xQueueCreateCountingSemaphoreStatic xQueueCreateCountingSemaphore
        xQueueGenericSend xQueueReceive xQueueSemaphoreTake xQueuePeek uxQueueMessagesWaiting
        uxQueueSpacesAvailable vQueueDelete vQueueWaitForMessageRestricted""",
    "timers": """xTimerCreateTimerTask xTimerCreate xTimerCreateStatic prvInitialiseNewTimer
        prvReloadTimer prvProcessExpiredTimer prvTimerTask prvSwitchTimerLists
        prvCheckForValidListAndQueue prvInsertTimerInActiveList""",
}


def place_tasks(sdk):
    if "esp-idf: v5.5.5 " not in (sdk / "versions.txt").read_text():
        raise RuntimeError("Recheck FreeRTOS linker placement for the new SDK")
    original = (sdk / "ld/sections.ld").read_text()
    tool = env.WhereIs("xtensa-esp32-elf-objdump")
    objects = subprocess.check_output([tool, "-h", str(sdk / "lib/libfreertos.a")], text=True)
    lines = original.splitlines()
    generic = next(i for i, s in enumerate(lines) if s.startswith(" *libfreertos.a:(EXCLUDE_FILE"))
    tasks = next(i for i, s in enumerate(lines) if s.startswith(" *libfreertos.a:tasks.*(.literal."))
    iram, flash = [], []
    for module, names in FLASH.items():
        pattern = "*libfreertos.a:" + module + ".*"
        if module == "tasks":
            sections = lines[tasks].split("(", 1)[1].rstrip(")").split()
        else:
            block = objects.split(module + ".c.obj:", 1)[1].split("file format", 2)[1]
            sections = re.findall(r"^\s*\d+\s+(\.(?:text|literal)(?:\.\S+)?)\s", block, re.M)
            if not sections or ".text" not in sections:
                raise RuntimeError("Unexpected FreeRTOS sections for " + module)
            lines[generic] = lines[generic].replace("EXCLUDE_FILE(", "EXCLUDE_FILE(" + pattern + " ")
        movable = [s for s in sections if s.split(".", 2)[-1] in names.split()]
        if not movable:
            raise RuntimeError("Missing movable sections for " + module)
        iram.append(" " + pattern + "(" + " ".join(s for s in sections if s not in movable) + ")")
        flash.append(" " + pattern + "(" + " ".join(movable) + ")")
    lines[tasks] = "\n".join(iram)
    lines.insert(lines.index(" mutable[flash_text]"), "\n".join(flash))
    path = Path(env.subst("$BUILD_DIR")) / "gofa_sections.ld"
    path.parent.mkdir(exist_ok=True, parents=True)
    path.write_text("\n".join(lines) + "\n")
    return str(path)


sdk = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32-esp32-libs"))
script = place_tasks(sdk)
build = Path(env.subst("$BUILD_DIR"))
generate(Path(env.subst("$PROJECT_LIBDEPS_DIR/$PIOENV")) / "lvgl", build / "gofa_fonts.inc")
projenv.Append(CPPPATH=[str(build)])
flags = [script if opt == "sections.ld" else opt for opt in env.Flatten(env["LINKFLAGS"]) if opt != "-fno-lto"]
if script not in flags:
    raise RuntimeError("Missing ESP32 sections.ld option")
env.Replace(LINKFLAGS=flags)
env.Append(LINKFLAGS=[
    "-fuse-linker-plugin", "-flto=4", "-Oz", "-mno-fix-esp32-psram-cache-issue",
    "-ffunction-sections", "-fdata-sections",
    # Smaller partitions limit spillover of C++ unwind tables into C code.
    "--param=lto-partitions=175", "--param=lto-min-partition=500", "-fno-inline-functions-called-once",
    "-Wl,-u,set_arduino_panic_handler",
    # Only shorten diagnostic text. NetworkClientSecure still returns the original TLS status.
    "-Wl,--wrap=mbedtls_strerror",
    # Link newlib's full formatters once for both regular and integer-only callers.
    "-Wl,--wrap=_svfiprintf_r,--defsym=__wrap__svfiprintf_r=_svfprintf_r",
    "-Wl,--wrap=__ssvfiscanf_r,--defsym=__wrap___ssvfiscanf_r=__ssvfscanf_r",
])
