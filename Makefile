# S-MU2000
#
#   make          собирает verify / boot / render / live
#                 render записывает MIDI-файл в WAV
#                 live   принимает MIDI-вход и воспроизводит звук в реальном времени
#   make check    запускает проверки, не требующие ROM (verify)
#   make test     регрессионные тесты (если ROM нет, запускается только verify)
#   make clean    очищает артефакты сборки
#
# Рассчитан на g++ из MSYS2 / MinGW-w64.
# Требуется C++20 (sh.cpp использует std::rotl / std::rotr).
#
#   make CROSS=windows   собирает exe / VST3 для Windows из macOS
#                 (требуется mingw-w64: brew install mingw-w64)

# Генерация звука ресурсоёмкая, поэтому повышаем оптимизацию. На 6% быстрее -O2
CXXFLAGS ?= -std=c++20 -O3 -Wall -Wformat-security -Wno-unused-variable -Wno-unused-but-set-variable

# ---- Платформа ---------------------------------------------------------------
#
# Один и тот же файл собирается в Windows (MSYS2/MinGW-w64), Linux с кросс-компилятором
# MinGW и macOS.
#   Windows ... переменная OS равна Windows_NT
#   macOS   ... uname -s возвращает Darwin
#
# Кросс-компиляция бинарников Windows на macOS с помощью mingw-w64:
#   brew install mingw-w64
#   make CROSS=windows
# Объектные файлы помещаются в build-windows/, чтобы нативная и кросс-сборка не смешивались.
# CXX/PYTHON/BUILD по-прежнему можно переопределить (например, CXX=x86_64-w64-mingw32-g++-posix).
PLATFORM := unknown
ifneq (,$(filter windows win win64 mingw mingw64,$(CROSS)))
PLATFORM := windows
CROSS_WINDOWS := 1
else ifeq ($(OS),Windows_NT)
PLATFORM := windows
else ifeq ($(shell uname -s),Darwin)
PLATFORM := macos
else ifeq ($(shell uname -s),Linux)
# Нативный Linux (задача #25). Кросс-сборка бинарников Windows из Linux по-прежнему
# запускается через `make CROSS=windows`; раньше она выбиралась автоматически при наличии
# mingw-w64, из-за чего скрывалась нативная сборка
PLATFORM := linux
else ifneq ($(shell command -v x86_64-w64-mingw32-g++ 2>/dev/null),)
PLATFORM := windows
ifeq ($(origin CXX),default)
CXX := x86_64-w64-mingw32-g++
endif
endif

ifdef CROSS_WINDOWS
ifdef UNIVERSAL
$(error CROSS=windows and UNIVERSAL=1 do not mix)
endif
ifdef ARCH
$(error CROSS=windows and ARCH=$(ARCH) do not mix -- the target is always x86_64 Windows)
endif
ifdef MARCH
$(error CROSS=windows and MARCH=$(MARCH) do not mix -- -march=native would probe the Mac CPU, not the Windows target)
endif
# Бинарники Windows не запускаются напрямую на macOS. Цели запуска (check, probe, test)
# передают эту переменную, поэтому `make CROSS=windows check WINE=wine` работает там, где
# есть Wine; иначе они останавливаются с сообщением вместо ошибки Exec format error
WINE ?=
endif

ifeq ($(PLATFORM),windows)
ifdef CROSS_WINDOWS
# `CXX ?= ...` оставил бы встроенный в make c++ (по той же причине, что и замена clang++
# ниже), поэтому меняем его только пока она остаётся значением по умолчанию
ifeq ($(origin CXX),default)
CXX      := x86_64-w64-mingw32-g++
endif
PYTHON   ?= python3
# Для ресурса иконки (src/app.rc) также нужен кросс-windres; обычного windres
# нет на macOS/Linux
WINDRES  ?= x86_64-w64-mingw32-windres
else
CXX      ?= g++
PYTHON   ?= python
WINDRES  ?= windres
endif
# Не зависеть от DLL MSYS2. При динамической линковке вне среды MSYS2
# (например, в обычном PowerShell) запуск молча завершается сбоем
LDFLAGS  ?= -static -static-libgcc -static-libstdc++
EXE      := .exe
# 32-битный MinGW (i686) по умолчанию считает числа с плавающей точкой в 80-битном
# промежуточном формате x87 (__FLT_EVAL_METHOD__=2). На x86-64/arm64 используется
# 64-битный SSE2, поэтому даже при одинаковом C++ округлении слегка различаются и
# побитовый render расходится с эталоном (признаки ±1 LSB появляются примерно через
# 9 секунд). Переводим вычисления на SSE2 для побитового совпадения с x64.
# На x86-64 это уже по умолчанию (фактически пустая операция), на arm64 не применяется.
ifneq (,$(filter i386 i486 i586 i686,$(firstword $(subst -, ,$(shell $(CXX) -dumpmachine 2>/dev/null)))))
CXXFLAGS += -mfpmath=sse -msse2
# **Типы с выравниванием больше 8 байт должны идти через выровненный new** (#287).
# GCC для i686 считает, что «обычный new и так выравнивает по 16 байт»
# (__STDCPP_DEFAULT_NEW_ALIGNMENT__ = 16), и вызывает обычный new для типов, требующих
# выравнивания, хотя malloc в msvcrt выравнивает только по 8 байт.
# У mu2000 есть массивы alignas(16) для платы гармоник, поэтому в зависимости от места
# выделения памяти программа падала на инструкции movaps (чаще всего в 32-битном VST2)
CXXFLAGS += -faligned-new=8
# __beginthreadex для i386 в libmsvcrt ссылается на обработчик SEH только через .sxdata,
# поэтому ld не вытягивает crt_handler.o из libmingw32 (на x64 SEH не используется,
# поэтому такой проблемы нет). Принудительно подключаем через --undefined
# (если использовать --require-defined, линковка остановится на новых средах MSYS2 i686,
# где этого имени нет, хотя там тесты с потоками проходят и без него)
#
# PLUGIN_API использует __stdcall. На 32 битах имя в DLL экспортируется как
# GetPluginFactory@0, и хост его не находит. --kill-at убирает суффикс @0
LDFLAGS  += -Wl,--undefined=___mingw_SEH_error_handler -Wl,--kill-at
endif
else ifeq ($(PLATFORM),linux)
CXX      ?= g++
PYTHON   ?= python3
LDFLAGS  ?=
EXE      :=
# std::thread и бэкенд ALSA требуют этот флаг как при компиляции, так и при линковке
CXXFLAGS += -pthread
LDFLAGS  += -pthread
else
# `CXX ?= clang++` не сработает: make уже задаёт CXX (как c++), а `?=` не трогает
# уже определённую переменную. Поэтому меняем её только пока она остаётся по умолчанию
ifeq ($(origin CXX),default)
CXX      := clang++
endif
# На macOS используется python3; обычный "python" там обычно отсутствует
PYTHON   ?= python3
LDFLAGS  ?=
EXE      :=
# Apple Clang строже GCC. В импортированных исходниках MAME не указан override
# у виртуальных функций, поэтому отключаем только это предупреждение вместо правки файлов:
# это сохраняет минимальный diff для отправки исправлений обратно в оригинал
CXXFLAGS += -Wno-inconsistent-missing-override
#
# Сборка под одну архитектуру или обе. По умолчанию: архитектура текущей машины.
#   make ARCH=arm64   / make ARCH=x86_64   / make UNIVERSAL=1
# Бэкенд JIT для x86-64 генерирует машинный код x86-64, а для arm64 — код arm64,
# поэтому каждой ветке нужны объектные файлы своей архитектуры. Они не смешиваются,
# и каталог с обоими вариантами не слинкуется (или слинкует не ту половину), поэтому
# каждый вариант получает собственный каталог сборки — см. BUILD ниже
ifdef UNIVERSAL
CXXFLAGS += -arch arm64 -arch x86_64
else ifdef ARCH
CXXFLAGS += -arch $(ARCH)
endif
endif

# Подстройка под собственный процессор даёт ещё около 4% скорости, но бинарник перестанет
# работать на других машинах:
#   make MARCH=native
ifdef MARCH
CXXFLAGS += -march=$(MARCH)
endif
CXXFLAGS += -I src -I src/compat
# Пересобирать .o при изменении заголовочных файлов
CXXFLAGS += -MMD -MP

# Объектные файлы разделены по архитектурам, поэтому кросс-сборка получает свой каталог
# (build-universal, build-x86_64) и не переиспользует нативный build/ — раньше запуск
# `ARCH=x86_64 make` после нативной сборки падал на этапе линковки с ошибкой об
# архитектуре файлов .o. Передача BUILD=... по-прежнему переопределяет путь, а обычный
# `make` продолжает использовать build/
ifeq ($(origin BUILD),undefined)
ifeq ($(PLATFORM),linux)
# Рабочий каталог часто общий со сборкой Windows (WSL, сетевая папка),
# и два набора объектных файлов не должны смешиваться
BUILD := build-linux
endif
ifdef CROSS_WINDOWS
BUILD := build-windows
else ifdef UNIVERSAL
BUILD := build-universal
else ifdef ARCH
BUILD := build-$(ARCH)
endif
endif
ASIO ?= 0
ifeq ($(ASIO),1)
ifeq ($(PLATFORM),windows)
ifeq ($(origin BUILD),undefined)
BUILD := build-asio
else ifeq ($(origin BUILD),file)
BUILD := $(BUILD)-asio
endif
else
$(error ASIO=1 is supported only by Windows builds)
endif
endif
BUILD ?= build
ifeq ($(PLATFORM),windows)
ifeq ($(ASIO),1)
CMAKE ?= cmake
PORTAUDIO_LIB := $(BUILD)/portaudio/libportaudio.a
CXXFLAGS += -DSMU2000_ASIO=1 -I third_party/portaudio/include
PORTAUDIO_SRC := src/ui/audio_out_portaudio.cpp
PORTAUDIO_LIBS := -ldsound -luuid -lwinmm -lole32
$(PORTAUDIO_LIB): third_party/portaudio/CMakeLists.txt third_party/portaudio/cmake/modules/FindASIO.cmake
	$(CMAKE) -S third_party/portaudio -B $(BUILD)/portaudio -G "$(if $(CROSS_WINDOWS),Unix Makefiles,MinGW Makefiles)" -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER="$(subst g++,gcc,$(CXX))" -DCMAKE_CXX_COMPILER="$(CXX)" -DCMAKE_BUILD_TYPE=Release -DPA_BUILD_SHARED_LIBS=OFF -DPA_USE_ASIO=ON -DPA_USE_DS=ON
	$(CMAKE) --build $(BUILD)/portaudio --parallel 4
$(BUILD)/ASIO-GPL-3.0.txt: third_party/portaudio/ASIO-GPL-3.0.txt
	@mkdir -p $(dir $@)
	cp $(firstword $^) $@
all: $(BUILD)/ASIO-GPL-3.0.txt
endif
endif

# Тесты меню не требуют ROM или аудиооборудования. Открытие реальных выходов
# с тишиной включается опционально: make check-audio-output AUDIO_DEVICES=1.
ifeq ($(PLATFORM),windows)
AUDIO_OUTPUT_TEST_SRC := src/ui/audio_out.cpp $(PORTAUDIO_SRC)
AUDIO_OUTPUT_TEST_LIBS := -lole32 -lavrt -lwinmm -ldsound -luuid
else ifeq ($(PLATFORM),macos)
# Бэкенд macOS объединяет общий путь рендеринга и запросы к HAL, поэтому тест также
# линкует audio_apple.mm — и компилирует его как Objective-C++ с ARC, как и правило
# %.mm для macOS.
# audio_in_mac.cpp подключается заодно, так как audio_apple.mm содержит обе половины,
# а часть записи запрашивает свои данные у платформы (по той же причине live линкует
# его: MAC_IO_OBJS). Тест её не вызывает.
AUDIO_OUTPUT_TEST_SRC := src/ui/audio_out_mac.cpp src/ui/audio_in_mac.cpp \
                        src/ui/audio_apple.mm src/ui/session_mac.cpp
AUDIO_OUTPUT_TEST_FLAGS := -fobjc-arc
AUDIO_OUTPUT_TEST_LIBS := -framework AudioToolbox -framework CoreAudio -framework CoreFoundation \
                         -framework AVFAudio -framework Foundation
else
AUDIO_OUTPUT_TEST_SRC := src/ui/audio_out_linux.cpp
AUDIO_OUTPUT_TEST_LIBS := -lasound
endif

$(BUILD)/audio_output_test$(EXE): tools/test_audio_output.cpp $(AUDIO_OUTPUT_TEST_SRC) $(PORTAUDIO_LIB) \
                               src/ui/audio_output_switch.h src/ui/audio_out.h \
                               src/ui/menu.h src/ui/texts.h src/ui/texts_en.h src/ui/texts_ja.h
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(AUDIO_OUTPUT_TEST_FLAGS) -o $@ tools/test_audio_output.cpp $(AUDIO_OUTPUT_TEST_SRC) $(PORTAUDIO_LIB) $(LDFLAGS) $(AUDIO_OUTPUT_TEST_LIBS)

.PHONY: check-audio-output
check-audio-output: $(BUILD)/audio_output_test$(EXE)
	$(WINE) $(BUILD)/audio_output_test$(EXE) $(if $(AUDIO_DEVICES),--devices)

# Аналогичный тест для части записи звука. Проверка списка устройств работает везде;
# --devices открывает реальное устройство при его наличии (AUDIO_DEVICES=1).
ifeq ($(PLATFORM),windows)
AUDIO_INPUT_TEST_SRC := src/ui/audio_in.cpp
AUDIO_INPUT_TEST_LIBS := -lole32 -lavrt -lwinmm
else ifeq ($(PLATFORM),macos)
# Входная часть находится в audio_apple.mm рядом с выходной, поэтому этот тест
# линкует ту же пару: бэкенд, содержащий обе части, и два платформенных файла,
# отвечающих на его запросы. Тест проверяет list() и pop(), обеспечивая то же
# покрытие на тех же исходниках.
AUDIO_INPUT_TEST_SRC := src/ui/audio_out_mac.cpp src/ui/audio_in_mac.cpp \
                        src/ui/audio_apple.mm src/ui/session_mac.cpp
AUDIO_INPUT_TEST_FLAGS := -fobjc-arc
AUDIO_INPUT_TEST_LIBS := -framework AudioToolbox -framework CoreAudio -framework CoreFoundation \
                        -framework AVFAudio -framework Foundation
else
AUDIO_INPUT_TEST_SRC := src/ui/audio_in_linux.cpp
AUDIO_INPUT_TEST_LIBS := -lasound
endif

$(BUILD)/audio_input_test$(EXE): tools/test_audio_input.cpp $(AUDIO_INPUT_TEST_SRC) \
                                src/ui/audio_in.h src/ui/audio_out.h src/ui/lang.h
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(AUDIO_INPUT_TEST_FLAGS) -o $@ tools/test_audio_input.cpp \
	    $(AUDIO_INPUT_TEST_SRC) $(LDFLAGS) $(AUDIO_INPUT_TEST_LIBS)

.PHONY: check-audio-input
check-audio-input: $(BUILD)/audio_input_test$(EXE)
	$(WINE) $(BUILD)/audio_input_test$(EXE) $(if $(AUDIO_DEVICES),--devices)

# Встроенные эффекты сами по себе (src/dsp/README.md): небольшая утилита и рабочий
# пример без остального эмулятора. check-fx прогоняет каждый тип эффекта по краям
# и середине диапазона параметров и падает при NaN, бесконечности или переполнении.
# ROM не требуется.
$(BUILD)/fxdemo$(EXE): tools/fxdemo/fxdemo.cpp $(wildcard src/dsp/*.h) src/xg/fx_params.h
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ tools/fxdemo/fxdemo.cpp $(LDFLAGS)

.PHONY: fxdemo check-fx
fxdemo: $(BUILD)/fxdemo$(EXE)
check-fx: $(BUILD)/fxdemo$(EXE)
	$(WINE) $(BUILD)/fxdemo$(EXE) --selftest
# Пользовательский каталог данных — то же место, куда указывает config_dir() из
# compat/paths.h, где уже лежат roms/, nvram/ и файлы .ini. Графика панели
# размещается рядом в подкаталоге panel/, и find_default() ищет её там (шаг 3),
# так как это единственное место, где однофайловый формат плагина может хранить
# графику: у одиночного .clap или .dll нет бандла с Resources/panel.
#
# Привязано к PLATFORM, а не к uname: этот Makefile поддерживает кросс-сборку,
# и запрос к *хосту* поместил бы графику цели Linux или Windows в каталог macOS.
ifeq ($(PLATFORM),windows)
# LOCALAPPDATA — путь Windows; прямые слеши лучше подходят для cp и mkdir. При
# настройке с другого хоста переменная не задана, и пустой префикс заставил бы
# рецепт писать в "/S-MU2000/panel", поэтому откатываемся на $HOME в MSYS2.
PANEL_DATA_DIR := $(if $(LOCALAPPDATA),$(subst \,/,$(LOCALAPPDATA)),$(HOME)/AppData/Local)/S-MU2000/panel
else ifeq ($(PLATFORM),macos)
PANEL_DATA_DIR := $(HOME)/Library/Application Support/S-MU2000/panel
else
# config_dir() предпочитает XDG_DATA_HOME, если она задана, поэтому проверяем её первой
PANEL_DATA_DIR := $(if $(XDG_DATA_HOME),$(XDG_DATA_HOME),$(HOME)/.local/share)/S-MU2000/panel
endif

# **Цель по умолчанию — `all`, заданная явно.** Без этого ею становится первое
# правило в файле, а этот блок расположен выше строк `all:`: обычный `make`
# запускал install-panel-art и ничего не собирал, а `make CROSS=windows`
# компилировал ноль файлов и копировал графику панели в ~/AppData/Local.
.DEFAULT_GOAL := all

# Ни картинки, ни panel.txt не перезаписываются. panel.txt — единственный файл,
# который пользователь редактирует сам (doc/panel-editing.md), и ваш panel.txt может
# ссылаться на собственные изображения, поэтому замена картинок при сохранении
# старого panel.txt привела бы к расхождению описания и графики. Удалите то, что
# хотите вернуть к штатной версии. Цель .PHONY, так как не создаёт собственного файла.
.PHONY: install-panel-art
install-panel-art:
	@mkdir -p "$(PANEL_DATA_DIR)"
	@for f in art/real/*.png art/real/panel.txt; do \
		test -e "$$f" || continue; \
		cp -n "$$f" "$(PANEL_DATA_DIR)/" 2>/dev/null || \
			test -e "$(PANEL_DATA_DIR)/$$(basename $$f)" || \
			cp -f "$$f" "$(PANEL_DATA_DIR)/"; \
	done
	@echo "Графика панели скопирована в: $(PANEL_DATA_DIR)"

SRCS := \
	src/compat/compat.cpp \
	src/sampling.cpp \
	src/smartmedia.cpp \
	src/card_fs.cpp \
	src/card_folder.cpp \
	src/m2a.cpp \
	src/mame/sound/swp30.cpp \
	src/mame/sound/swp30_jit.cpp \
	src/mame/video/hd44780.cpp \
	src/mame/machine/sci4.cpp \
	src/mame/cpu/sh.cpp \
	src/mame/cpu/sh2.cpp 	src/mame/cpu/sh2_jit.cpp \
	src/compat/a64asm.cpp \
	src/mame/cpu/sh7042.cpp \
	src/mame/cpu/sh_adc.cpp \
	src/mame/cpu/sh_bsc.cpp \
	src/mame/cpu/sh_cmt.cpp \
	src/mame/cpu/sh_dmac.cpp \
	src/mame/cpu/sh_intc.cpp \
	src/mame/cpu/sh_mtu.cpp \
	src/mame/cpu/sh_port.cpp \
	src/mame/cpu/sh_sci.cpp

OBJS := $(SRCS:%.cpp=$(BUILD)/%.o)

ifeq ($(PLATFORM),windows)
# vst3 и vst3probe определены ниже. Переменные пока пустые, поэтому пишем именами
all: $(BUILD)/verify$(EXE) $(BUILD)/boot$(EXE) $(BUILD)/render$(EXE) \
     $(BUILD)/live$(EXE) $(BUILD)/midisend$(EXE) $(BUILD)/panel$(EXE) $(BUILD)/gui$(EXE) \
     $(BUILD)/statetest$(EXE) $(BUILD)/rec$(EXE) $(BUILD)/blocktime$(EXE) \
     vst3 $(BUILD)/vst3probe$(EXE) clap $(BUILD)/clapprobe$(EXE) \
     vsti $(BUILD)/vstiprobe$(EXE)
else ifeq ($(PLATFORM),linux)
# Linux (задача #25). Оконная программа (gui, SDL3 + Cairo) и плагины без GUI
# также собираются здесь (doc/porting-linux-gui.md)
all: $(BUILD)/verify$(EXE) $(BUILD)/boot$(EXE) $(BUILD)/render$(EXE) \
     $(BUILD)/panel$(EXE) $(BUILD)/statetest$(EXE) $(BUILD)/blocktime$(EXE) \
     $(BUILD)/live$(EXE) $(BUILD)/gui$(EXE) \
     vst3 $(BUILD)/vst3probe$(EXE) clap $(BUILD)/clapprobe$(EXE)
else
# macOS. vst3 и vst3probe определены ниже
all: $(BUILD)/verify$(EXE) $(BUILD)/boot$(EXE) $(BUILD)/render$(EXE) \
     $(BUILD)/panel$(EXE) $(BUILD)/statetest$(EXE) $(BUILD)/live$(EXE) \
     $(BUILD)/gui$(EXE) $(BUILD)/blocktime$(EXE) vst3 $(BUILD)/vst3probe$(EXE) \
     au $(BUILD)/aubprobe$(EXE)
endif
$(BUILD)/verify$(EXE): $(OBJS) $(BUILD)/src/smf.o $(BUILD)/src/verify.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD)/boot$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/boot.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# Измеряет, сколько миллисекунд занимает расчёт 1 блока. Аудиоустройство не используется.
# Нижняя граница задержки определяется этим наихудшим значением (doc/todo.md, пункт 2)
#
# Берёт таймер из smu2000::perf_ticks(), который использует QueryPerformanceCounter
# в Windows и монотонные часы в macOS, поэтому теперь собирается на обеих платформах
$(BUILD)/blocktime$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/smf.o $(BUILD)/src/blocktime.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# Проверяет таблицу определения слоёв параметров на прошивке (doc/params.md)
$(BUILD)/xgtest$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/xg/model.o $(BUILD)/src/xgtest.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# Проверяет адреса параметров эффектов (1-16) на прошивке (doc/fx-params.md)
$(BUILD)/fx_probe$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/fx_probe.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# Формирует таблицу параметров инсерт-эффектов (src/xg/fx_params.h) по LCD прошивки (doc/pc-editor.md).
#   build/fxsweep.exe ../MU2000/roms - fxsweep.txt
#   python tools/fxsweep/make_fx_params.py fxsweep.txt src/xg/fx_params.h
$(BUILD)/fxsweep$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/tools/fxsweep/fxsweep.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# Проверяет параметры реверберации, хоруса и вариации по типам на прошивке (src/xg/sysfx.h).
#   build/sysfx_check.exe ../MU2000/roms - sysfx.txt
$(BUILD)/sysfx_check$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/tools/fxsweep/sysfx_check.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# Воспроизводит звук без запуска SH-2 (doc/native-engine.md, этап 2).
#   build/nativeplay.exe ../MU2000/roms out.wav -b 0,0,0 -n 60
$(BUILD)/nativeplay$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/tools/native/nativeplay.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# Собирает пары записей тембров (84 байта из ROM) и регистров SWP30 (doc/native-engine.md, этап 1).
#   build/voicesweep.exe ../MU2000/roms - voicesweep.txt
$(BUILD)/voicesweep$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/tools/voicesweep/voicesweep.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD)/render$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/smf.o $(BUILD)/src/render.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# samptest проверяет полный цикл сэмплирования (запись и прослушивание)
$(BUILD)/samptest$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/samptest.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# smpre — утилита анализа для поиска управляющей информации сэмплирования (не входит в all)
$(BUILD)/smpre$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/smpre.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# statetest проверяет корректность сохранения и восстановления состояния
$(BUILD)/statetest$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/smf.o $(BUILD)/src/statetest.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# panel управляет передней панелью (LCD и кнопками) только в текстовом режиме
$(BUILD)/panel$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/smf.o $(BUILD)/src/panel.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# ПК-редактор (doc/pc-editor.md). Dear ImGui (MIT), встроен в third_party/imgui.
# Задача платформы — только окно и рендерер: Windows использует Win32 + Direct3D 11,
# macOS использует AppKit + Metal (src/ui/pc_window*.cpp/.mm). Представления общие.
IMGUI_DIR   := third_party/imgui
IMGUI_CORE  := $(IMGUI_DIR)/imgui.cpp $(IMGUI_DIR)/imgui_draw.cpp \
               $(IMGUI_DIR)/imgui_tables.cpp $(IMGUI_DIR)/imgui_widgets.cpp
IMGUI_FLAGS := -I $(IMGUI_DIR)

# Триангуляция для заливки SVG с отверстиями
EARCUT_INC  := -I third_party/earcut.hpp/include
CXXFLAGS += $(EARCUT_INC)
# ---- Порты под Windows (аудио, MIDI, дисплей) и VST3 -------------------------
#
# Они по-прежнему вызывают Windows API напрямую. Версии для macOS добавляются
# по мере портирования как src/ui/*_mac.cpp и перечислены в ветке ниже
ifeq ($(PLATFORM),windows)

# без поддержки геймпада, поэтому XInput не нужен
IMGUI_FLAGS += -DIMGUI_IMPL_WIN32_DISABLE_GAMEPAD
IMGUI_SRCS := $(IMGUI_CORE) \
              $(IMGUI_DIR)/backends/imgui_impl_win32.cpp \
              $(IMGUI_DIR)/backends/imgui_impl_dx11.cpp
PC_SRCS    := src/ui/pc_editor.cpp src/ui/pc_window.cpp src/ui/xg_ui.cpp src/ui/overview.cpp src/ui/fx_editor.cpp src/ui/fx_help.cpp src/ui/part_shapes.cpp src/ui/master_editor.cpp src/ui/sampling_editor.cpp src/ui/sampling_romwave.cpp src/ui/sampling_presets.cpp src/ui/sampling_library.cpp src/ui/fx_icons.cpp
PC_OBJS    := $(IMGUI_SRCS:%.cpp=$(BUILD)/imgui/%.o) $(PC_SRCS:%.cpp=$(BUILD)/imgui/%.o)

# gui выводит экран в стиле передней панели реального устройства
UI_SRCS := src/ui/panel.cpp src/ui/editor.cpp src/ui/effects.cpp src/ui/png.cpp \
           src/ui/audio_out.cpp $(PORTAUDIO_SRC) src/ui/audio_in.cpp src/ui/midi_in.cpp src/ui/midi_out.cpp \
           src/ui/layout.cpp src/ui/svg.cpp src/ui/player.cpp src/xg/model.cpp
UI_OBJS := $(UI_SRCS:%.cpp=$(BUILD)/%.o)

# Иконка приложения: ICON 1 в ресурсах — то, что window_win.cpp загружает для класса
# окна. windres ищет .ico относительно src/app.rc, поэтому одно правило работает
# для сборок x64 и 32-бит
WIN_RES := $(BUILD)/app.res.o
$(WIN_RES): src/app.rc art/icon/smu2000.ico
	@mkdir -p $(dir $@)
	$(WINDRES) $(firstword $^) -O coff -o $@

$(BUILD)/imgui/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

$(BUILD)/src/gui.o: CXXFLAGS += $(IMGUI_FLAGS)

# Классы приложения подключают app.h, чьи заголовки редактора требуют imgui.h
$(BUILD)/src/ui/app_win.o: CXXFLAGS += $(IMGUI_FLAGS)
$(BUILD)/src/ui/window_win.o: CXXFLAGS += $(IMGUI_FLAGS)
# src/ui/ рисует через ui/draw_imgui.h, поэтому им нужен imgui.h в путях поиска;
# одно общее правило перекрывает построчные (срабатывает раньше общего ниже)
$(BUILD)/src/ui/%.o: src/ui/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

$(BUILD)/gui$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/smf.o $(UI_OBJS) $(PC_OBJS) $(BUILD)/src/gui.o $(BUILD)/src/ui/app_win.o $(BUILD)/src/ui/window_win.o $(PORTAUDIO_LIB) $(WIN_RES)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -lwinmm -lole32 -lgdi32 -luser32 -lavrt -lcomdlg32 -lshell32 	       -ld3d11 -ldxgi -ld3dcompiler -ldwmapi -limm32 $(PORTAUDIO_LIBS)

# midisend отправляет MIDI-файл на MIDI-выход в реальном времени (для проверки live)
$(BUILD)/midisend$(EXE): $(OBJS) $(BUILD)/src/smf.o $(BUILD)/src/midisend.o $(BUILD)/src/compat/compat.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -lwinmm -lole32 -lavrt

# rec записывает аудиовход в WAV для сверки со звуком реального устройства (вход S/PDIF).
# Умеет воспроизводить MIDI на устройство во время записи, поэтому реальный аппарат и
# эмулятор можно сравнить на одной партитуре за один проход
$(BUILD)/rec$(EXE): $(OBJS) $(BUILD)/src/smf.o $(BUILD)/src/rec.o $(BUILD)/src/compat/compat.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -lwinmm -lole32 -luuid

# live использует только WASAPI, даже при сборке с ASIO=1.
LIVE_AUDIO_OBJ := $(BUILD)/src/ui/audio_out.o
LIVE_MAIN_OBJ := $(BUILD)/src/live.o
ifeq ($(ASIO),1)
LIVE_AUDIO_OBJ := $(BUILD)/native/src/ui/audio_out.o
LIVE_MAIN_OBJ := $(BUILD)/native/src/live.o
$(BUILD)/native/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(filter-out -DSMU2000_ASIO=1,$(CXXFLAGS)) -c -o $@ $(firstword $^)
endif
$(BUILD)/live$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/ui/midi_in.o $(LIVE_AUDIO_OBJ) $(LIVE_MAIN_OBJ)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -lwinmm -lole32 -luuid -lavrt

# ---- VST3-плагин
#
# Steinberg SDK не используется, встроены только определения интерфейсов (MIT).
# См. third_party/vst3/README.md.
#
#   make vst3           создаёт бандл в build/S-MU2000.vst3/
#   make install-vst3   копирует его в каталог VST3

VST3_DIR  := $(BUILD)/S-MU2000.vst3
VST3_BIN  := $(VST3_DIR)/Contents/x86_64-win/S-MU2000.vst3
VST3_INC  := -I third_party/vst3

VST3_SDK_SRCS := 	third_party/vst3/pluginterfaces/base/funknown.cpp 	third_party/vst3/pluginterfaces/base/coreiids.cpp 	third_party/vst3/pluginterfaces/base/conststringtable.cpp 	third_party/vst3/pluginterfaces/base/ustring.cpp

VST3_SRCS := src/vst3/plugin.cpp src/vst3/engine.cpp src/vst3/iids.cpp src/vst3/automation.cpp \
             src/vst3/view.cpp src/vst3/view_win.cpp \
             src/ui/panel.cpp src/ui/layout.cpp src/ui/svg.cpp src/ui/png.cpp src/ui/editor.cpp \
             src/ui/effects.cpp src/xg/model.cpp $(VST3_SDK_SRCS)
VST3_OBJS := $(VST3_SRCS:%.cpp=$(BUILD)/vst3obj/%.o)

$(BUILD)/vst3obj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(VST3_INC) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

# Фотореалистичная графика панели (art/real) копируется внутрь бандла. Плагин
# ищет ../Resources/panel/panel.txt относительно своего расположения (doc/panel-editing.md)
VST3_PANEL := $(VST3_DIR)/Contents/Resources/panel/panel.txt
vst3: $(VST3_BIN) $(VST3_PANEL)

$(VST3_PANEL): $(wildcard art/real/*.png) art/real/panel.txt art/lcdfont.txt
	@mkdir -p $(dir $@)
	@cp -f art/real/*.png art/real/panel.txt $(dir $@)
	# Шрифт ЖК-экрана, срисованный с реального устройства. Ищет Resources/lcdfont.txt (src/lcdfont.h)
	@cp -f art/lcdfont.txt $(dir $@)../lcdfont.txt

# Окна ПК-редактора (список, редактор) открываются и из плагина. Используется тот же
# ui::pc_window, что и в gui.exe, поэтому добавляем сюда ImGui и графику ПК-редактора
$(VST3_BIN): $(OBJS) $(BUILD)/src/mu2000.o $(VST3_OBJS) $(PC_OBJS) $(WIN_RES)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -shared -o $@ $^ $(LDFLAGS) -lwinmm -lole32 -lgdi32 -luser32 -lavrt -lcomdlg32 -lshell32 -ld3d11 -ldxgi -ld3dcompiler -ldwmapi -limm32
	@mkdir -p $(VST3_DIR)/Contents/Resources
	@cp -f doc/vst3-readme.txt $(VST3_DIR)/Contents/Resources/README.txt 2>/dev/null || true
	# Уведомления об авторских правах. Лицензия BSD-3 требует прикладывать их при распространении бинарников
	@cp -f LICENSE $(VST3_DIR)/Contents/Resources/LICENSE.txt
	@cp -f NOTICE.txt $(VST3_DIR)/Contents/Resources/NOTICE.txt
# Установка в каталог по умолчанию. Могут потребоваться права администратора
VST3_INSTALL ?= $(PROGRAMFILES)/Common Files/VST3

install-vst3: $(VST3_BIN) $(VST3_PANEL)
ifdef CROSS_WINDOWS
ifeq ($(PROGRAMFILES),)
	$(error CROSS=windows: there is no Program Files here -- pass VST3_INSTALL=dir to copy the bundle somewhere you can pick it up from)
endif
endif
	rm -rf "$(VST3_INSTALL)/S-MU2000.vst3"
	cp -r $(VST3_DIR) "$(VST3_INSTALL)/"
	@echo "Установлено: $(VST3_INSTALL)/S-MU2000.vst3"

# Небольшая утилита, проверяющая, что фабрика плагина корректно представляется
$(BUILD)/vst3probe$(EXE): $(BUILD)/vst3obj/src/vst3/probe.o $(BUILD)/vst3obj/src/vst3/probe_host_win.o \
                         $(BUILD)/vst3obj/src/vst3/iids.o \
                         $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/funknown.o \
                         $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/coreiids.o \
                         $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/conststringtable.o \
                         $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/ustring.o \
                         $(BUILD)/src/smf.o $(BUILD)/src/compat/compat.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -lole32

probe: $(BUILD)/vst3probe$(EXE) $(VST3_BIN)
ifdef CROSS_WINDOWS
	$(if $(WINE),$(WINE) $(BUILD)/vst3probe$(EXE) $(VST3_BIN),$(error CROSS=windows: the probe is a Windows binary -- pass WINE=wine or copy build-windows/ to Windows))
else
	$(BUILD)/vst3probe$(EXE) $(VST3_BIN)
endif

# ---- CLAP-плагин
#
# Определения интерфейсов CLAP (MIT) встроены в third_party/clap. Движок и интерфейс
# используются напрямую от VST3-версии, отличается только обёртка src/clap/plugin.cpp.
#
#   make clap          собирает build/S-MU2000.clap (CLAP представляет собой одну DLL)
#   make install-clap  копирует его в каталог CLAP

CLAP_BIN  := $(BUILD)/S-MU2000.clap
CLAP_INC  := -I third_party/clap $(VST3_INC)
CLAP_OBJS := $(BUILD)/clapobj/src/clap/plugin.o $(filter-out $(BUILD)/vst3obj/src/vst3/plugin.o,$(VST3_OBJS))

$(BUILD)/clapobj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(CLAP_INC) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

clap: $(CLAP_BIN)

# Небольшой хост для запуска CLAP без DAW. Прогоняет тот же MIDI, что и vst3probe, для сверки звука
$(BUILD)/clapprobe$(EXE): $(BUILD)/clapobj/src/clap/probe.o $(BUILD)/src/smf.o $(BUILD)/src/compat/compat.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

# Как и в VST3, включаем сюда окна ПК-редактора (список и редактор)
$(CLAP_BIN): $(OBJS) $(BUILD)/src/mu2000.o $(CLAP_OBJS) $(PC_OBJS) $(WIN_RES)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -shared -o $@ $^ $(LDFLAGS) -lwinmm -lole32 -lgdi32 -luser32 -lavrt -lcomdlg32 -lshell32 -ld3d11 -ldxgi -ld3dcompiler -ldwmapi -limm32

CLAP_INSTALL ?= $(PROGRAMFILES)/Common Files/CLAP

install-clap: $(CLAP_BIN) install-panel-art
	mkdir -p "$(CLAP_INSTALL)"
	cp -f $(CLAP_BIN) "$(CLAP_INSTALL)/"
	@echo "Установлено: $(CLAP_INSTALL)/S-MU2000.clap"

# ---- Инструмент VST 2.4 (Windows)
#
# Устаревший SDK не используется. src/vsti/vst2_abi.h объявляет только бинарный
# интерфейс, необходимый этой обёртке. Движок и панель общие с VST3 и CLAP.

VSTI_BIN  := $(BUILD)/S-MU2000.dll
VSTI_OBJS := $(BUILD)/vstiobj/src/vsti/plugin.o \
             $(filter-out $(BUILD)/vst3obj/src/vst3/plugin.o,$(VST3_OBJS))

$(BUILD)/vstiobj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(VST3_INC) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

vsti: $(VSTI_BIN)

$(VSTI_BIN): $(OBJS) $(BUILD)/src/mu2000.o $(VSTI_OBJS) $(PC_OBJS) $(WIN_RES)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -shared -o $@ $^ $(LDFLAGS) -lwinmm -lole32 -lgdi32 -luser32 -lavrt -lcomdlg32 -lshell32 -ld3d11 -ldxgi -ld3dcompiler -ldwmapi -limm32

VSTI_INSTALL ?= $(PROGRAMFILES)/VstPlugins

install-vsti: $(VSTI_BIN) install-panel-art
	mkdir -p "$(VSTI_INSTALL)"
	cp -f $(VSTI_BIN) "$(VSTI_INSTALL)/"
	@echo "Установлено: $(VSTI_INSTALL)/S-MU2000.dll"

$(BUILD)/vstiprobe$(EXE): $(BUILD)/src/vsti/probe.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -luser32

vsti-probe: $(BUILD)/vstiprobe$(EXE) $(VSTI_BIN)
	$(BUILD)/vstiprobe$(EXE) $(VSTI_BIN)

# Audio Unit — это порт для macOS; здесь собирать нечего
au install-au au-probe check-au:
	@echo "Audio Unit — формат плагинов для macOS. См. doc/porting-macos.md"

else ifeq ($(PLATFORM),linux)

# ---- Порты под Linux (ALSA: вывод PCM, вход секвенсора). Задача #25
#
# Те же интерфейсы ui::, что и на двух других платформах; структура повторяет
# файлы macOS, с дескриптором устройства и рабочим потоком внутри реализации
LINUX_IO_OBJS := $(BUILD)/src/ui/audio_out_linux.o $(BUILD)/src/ui/midi_in_linux.o

$(BUILD)/live$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(LINUX_IO_OBJS) $(BUILD)/src/live.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -lasound

# ---- GUI и плагины для Linux (doc/porting-linux-gui.md) ----------------------
#
# gui — это окно SDL3, отрисовывающее общую панель через Dear ImGui. Плагины
# представляют собой разделяемые объекты ELF пока без собственного GUI (хосты
# используют свой стандартный интерфейс). Требуются libfontconfig-dev и libsdl3-dev
# наряду с libasound2-dev.

LINUX_GUI_CFLAGS := $(shell pkg-config --cflags fontconfig 2>/dev/null)
LINUX_GUI_LIBS := $(shell pkg-config --libs fontconfig 2>/dev/null)
LINUX_SDL_CFLAGS := $(shell pkg-config --cflags sdl3 2>/dev/null)
LINUX_SDL_LIBS := $(shell pkg-config --libs sdl3 2>/dev/null)
CXXFLAGS += $(LINUX_GUI_CFLAGS)
# Всё также линкуется в .so-плагины, поэтому собираем позиционно-независимый код
CXXFLAGS += -fPIC

# Вывод ALSA MIDI + захват аудио (в исходной задаче #25 были только вывод PCM и вход
# секвенсора). Та же структура POSIX-классов, что и в заголовках macOS.
LINUX_EXTRA_IO_OBJS := $(BUILD)/src/ui/midi_out_linux.o $(BUILD)/src/ui/audio_in_linux.o

$(BUILD)/src/ui/midi_out_linux.o $(BUILD)/src/ui/audio_in_linux.o: CXXFLAGS += $(shell pkg-config --cflags alsa 2>/dev/null)

# Представления ПК-редактора компилируются для gui; бэкенд не линкуется до тех пор,
# пока не используется (ниже подключены встроенные без изменений бэкенды Dear ImGui SDL3).
IMGUI_DIR   := third_party/imgui
IMGUI_CORE  := $(IMGUI_DIR)/imgui.cpp $(IMGUI_DIR)/imgui_draw.cpp \
               $(IMGUI_DIR)/imgui_tables.cpp $(IMGUI_DIR)/imgui_widgets.cpp
IMGUI_FLAGS := -I $(IMGUI_DIR)

$(BUILD)/imgui/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(IMGUI_FLAGS) $(LINUX_SDL_CFLAGS) -c -o $@ $(firstword $^)

IMGUI_OBJS := $(IMGUI_CORE:%.cpp=$(BUILD)/imgui/%.o)

# Бэкенды Dear ImGui SDL3: платформенный плюс SDL_gpu в качестве рендерера.
# Встроены без изменений из соответствующего релиза ImGui, как и остальное.
# Оригинал предпочитает SDL_gpu вместо SDL_Renderer там, где доступны оба
# (docs/BACKENDS.md), что также избавляет загрузку текстуры LCD в каждом кадре от CPU-блиттера.
IMGUI_SDL_BACKENDS := third_party/imgui/backends/imgui_impl_sdl3.cpp \
                      third_party/imgui/backends/imgui_impl_sdlgpu3.cpp
IMGUI_SDL_OBJS := $(IMGUI_SDL_BACKENDS:%.cpp=$(BUILD)/imgui/%.o)

LINUX_GUI_SRCS := src/ui/panel.cpp src/ui/layout.cpp src/ui/svg.cpp \
                  src/ui/editor.cpp src/ui/effects.cpp src/ui/png.cpp \
                  src/ui/player.cpp src/xg/model.cpp \
                  src/ui/xg_ui.cpp src/ui/fx_help.cpp src/ui/fx_icons.cpp \
                  src/ui/sdl_popup.cpp \
                  src/ui/window_sdl.cpp \
                  src/ui/app_linux.cpp \
                  src/ui/pc_window_linux.cpp \
                  src/ui/pc_editor.cpp src/ui/overview.cpp src/ui/fx_editor.cpp \
                  src/ui/part_shapes.cpp src/ui/master_editor.cpp src/ui/sampling_editor.cpp src/ui/sampling_romwave.cpp src/ui/sampling_presets.cpp src/ui/sampling_library.cpp
LINUX_GUI_OBJS := $(LINUX_GUI_SRCS:%.cpp=$(BUILD)/guiobj/%.o)

$(BUILD)/guiobj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(IMGUI_FLAGS) $(LINUX_SDL_CFLAGS) -c -o $@ $(firstword $^)

$(BUILD)/src/gui_linux.o: CXXFLAGS += $(IMGUI_FLAGS) $(LINUX_SDL_CFLAGS)

$(BUILD)/gui$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/smf.o \
                    $(LINUX_GUI_OBJS) $(IMGUI_OBJS) \
                    $(IMGUI_SDL_OBJS) $(LINUX_IO_OBJS) $(LINUX_EXTRA_IO_OBJS) \
                    $(BUILD)/src/gui_linux.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -lasound $(LINUX_GUI_LIBS) $(LINUX_SDL_LIBS)

# ---- VST3-плагин (Linux)
#
# Steinberg SDK не используется, только заголовочные файлы интерфейсов (MIT) в
# third_party/vst3. Бандл содержит ELF .so в Contents/x86_64-linux/; хосты открывают
# его через dlopen, вызывают ModuleEntry, затем GetPluginFactory (без InitDll и CFBundle).
# Библиотека .so без ModuleEntry/ModuleExit пропускается (задача #247).

VST3_DIR  := $(BUILD)/S-MU2000.vst3
VST3_BIN  := $(VST3_DIR)/Contents/x86_64-linux/S-MU2000.so
VST3_INC  := -I third_party/vst3

VST3_SDK_SRCS := \
	third_party/vst3/pluginterfaces/base/funknown.cpp \
	third_party/vst3/pluginterfaces/base/coreiids.cpp \
	third_party/vst3/pluginterfaces/base/conststringtable.cpp \
	third_party/vst3/pluginterfaces/base/ustring.cpp

LINUX_PANEL_SRCS := src/ui/panel.cpp src/ui/layout.cpp src/ui/svg.cpp src/ui/png.cpp src/ui/editor.cpp \
              src/ui/effects.cpp src/xg/model.cpp \
              src/ui/xg_ui.cpp src/ui/fx_help.cpp src/ui/fx_icons.cpp $(IMGUI_CORE)

VST3_SRCS := src/vst3/plugin.cpp src/vst3/engine.cpp src/vst3/iids.cpp src/vst3/automation.cpp \
             src/vst3/view.cpp src/vst3/plug_window_linux.cpp \
             $(LINUX_PANEL_SRCS) $(VST3_SDK_SRCS)
VST3_OBJS := $(VST3_SRCS:%.cpp=$(BUILD)/vst3obj/%.o)

$(BUILD)/vst3obj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(VST3_INC) $(IMGUI_FLAGS) $(LINUX_SDL_CFLAGS) -c -o $@ $(firstword $^)

# Фотореалистичная графика панели (art/real) копируется внутрь бандла. Плагин
# ищет ../Resources/panel/panel.txt относительно своего расположения (doc/panel-editing.md)
VST3_PANEL := $(VST3_DIR)/Contents/Resources/panel/panel.txt
vst3: $(VST3_BIN) $(VST3_PANEL)

$(VST3_PANEL): $(wildcard art/real/*.png) art/real/panel.txt art/lcdfont.txt
	@mkdir -p $(dir $@)
	@cp -f art/real/*.png art/real/panel.txt $(dir $@)
	# Шрифт ЖК-экрана, срисованный с реального устройства. Ищет Resources/lcdfont.txt (src/lcdfont.h)
	@cp -f art/lcdfont.txt $(dir $@)../lcdfont.txt

$(VST3_BIN): $(OBJS) $(BUILD)/src/mu2000.o $(VST3_OBJS) $(IMGUI_SDL_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -shared -o $@ $^ $(LDFLAGS) -lasound $(LINUX_GUI_LIBS) $(LINUX_SDL_LIBS)
	@mkdir -p $(VST3_DIR)/Contents/Resources
	@cp -f doc/vst3-readme.txt $(VST3_DIR)/Contents/Resources/README.txt 2>/dev/null || true
	@cp -f LICENSE $(VST3_DIR)/Contents/Resources/LICENSE.txt
	@cp -f NOTICE.txt $(VST3_DIR)/Contents/Resources/NOTICE.txt

VST3_INSTALL ?= $(HOME)/.vst3

install-vst3: $(VST3_BIN) $(VST3_PANEL)
	rm -rf "$(VST3_INSTALL)/S-MU2000.vst3"
	mkdir -p "$(VST3_INSTALL)"
	cp -r $(VST3_DIR) "$(VST3_INSTALL)/"
	@echo "Установлено: $(VST3_INSTALL)/S-MU2000.vst3"

$(BUILD)/vst3probe$(EXE): $(BUILD)/vst3obj/src/vst3/probe.o \
                          $(BUILD)/vst3obj/src/vst3/probe_host_linux.o \
                          $(BUILD)/vst3obj/src/vst3/iids.o \
                          $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/funknown.o \
                          $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/coreiids.o \
                          $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/conststringtable.o \
                          $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/ustring.o \
                          $(BUILD)/src/smf.o $(BUILD)/src/compat/compat.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -ldl

ROMS ?= roms

probe: $(BUILD)/vst3probe$(EXE) $(VST3_BIN)
	S_MU2000_ROMS=$(ROMS) $(BUILD)/vst3probe$(EXE) $(VST3_BIN)

# ---- CLAP-плагин (Linux)
#
# Тот же движок и панель без GUI, что и у VST3; отличается только src/clap/plugin.cpp.
# CLAP в Linux — это один ELF .so, обычно с расширением .clap.

CLAP_BIN  := $(BUILD)/S-MU2000.clap
CLAP_INC  := -I third_party/clap $(VST3_INC)
CLAP_OBJS := $(BUILD)/clapobj/src/clap/plugin.o $(filter-out $(BUILD)/vst3obj/src/vst3/plugin.o,$(VST3_OBJS))

$(BUILD)/clapobj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(CLAP_INC) $(IMGUI_FLAGS) $(LINUX_SDL_CFLAGS) -c -o $@ $(firstword $^)

clap: $(CLAP_BIN)

$(CLAP_BIN): $(OBJS) $(BUILD)/src/mu2000.o $(CLAP_OBJS) $(IMGUI_SDL_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -shared -o $@ $^ $(LDFLAGS) -lasound $(LINUX_GUI_LIBS) $(LINUX_SDL_LIBS)

$(BUILD)/clapprobe$(EXE): $(BUILD)/clapobj/src/clap/probe.o $(BUILD)/src/smf.o $(BUILD)/src/compat/compat.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -ldl

CLAP_INSTALL ?= $(HOME)/.clap

install-clap: $(CLAP_BIN) install-panel-art
	mkdir -p "$(CLAP_INSTALL)"
	cp -f $(CLAP_BIN) "$(CLAP_INSTALL)/"
	@echo "Установлено: $(CLAP_INSTALL)/S-MU2000.clap"

# Audio Unit — это порт для macOS; здесь собирать нечего
au install-au au-probe check-au:
	@echo "Audio Unit — формат плагинов для macOS. См. doc/porting-macos.md"

else # macOS

# ---- Порты под macOS (вывод CoreAudio, вход и выход CoreMIDI)
#
# Версия для Windows вызывает WinMM / WASAPI напрямую; здесь те же интерфейсы ui::
# реализованы через CoreAudio и CoreMIDI. И live, и gui работают через них.
#
# Для GUI дополнительно требуется окно — это AppKit (Cocoa) и CoreText для надписей панели.
#
# Минимальная версия macOS: 10.13 (High Sierra) по умолчанию для поддержки как старых
# Intel Mac, так и новых Apple Silicon (через Rosetta 2 или универсальный билд).
# UniformTypeIdentifiers подключён как weak_framework, чтобы старые macOS (10.13–10.15)
# не падали при запуске из-за отсутствующей системной библиотеки.
MACOSX_DEPLOYMENT_TARGET ?= 10.13
export MACOSX_DEPLOYMENT_TARGET
CXXFLAGS += -isystem src/compat/fs_shim -D_LIBCPP_DISABLE_AVAILABILITY
MAC_FRAMEWORKS := -framework CoreAudio -framework AudioToolbox \
                  -framework AVFAudio -framework Foundation \
                  -framework CoreMIDI -framework AudioUnit \
                  -framework CoreFoundation -framework CoreGraphics \
                  -framework CoreText -framework Cocoa \
                  -weak_framework UniformTypeIdentifiers \
                  -framework QuartzCore

# live нужен свой бэкенд; gui получает те же два через MAC_GUI_SRCS.
# audio_apple.o — общий путь рендеринга, который audio_out_mac.cpp делит с iOS;
# live линкует его напрямую, а gui — через MAC_GUI_SRCS ниже.
MAC_IO_OBJS := $(BUILD)/src/ui/audio_out_mac.o $(BUILD)/src/ui/audio_apple.o \
               $(BUILD)/src/ui/audio_in_mac.o $(BUILD)/src/ui/session_mac.o \
               $(BUILD)/src/ui/midi_in_apple.o

$(BUILD)/live$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(MAC_IO_OBJS) $(BUILD)/src/live.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) $(MAC_FRAMEWORKS)

# gui отрисовывает переднюю панель в стиле реального устройства.
#
# panel.cpp и соседние файлы — **те же исходники**, что и в сборке Windows;
# отличается только нижний слой. Dear ImGui + Metal заполняют интерфейс,
# а window_mac.mm управляет окном через AppKit (doc/porting-macos.md).
#
# window_mac.mm компилируется как Objective-C++, как и src/ui/shot_mac.mm.
MAC_GUI_SRCS := src/ui/panel.cpp src/ui/editor.cpp src/ui/effects.cpp \
                src/ui/png.cpp src/ui/layout.cpp src/ui/svg.cpp src/ui/player.cpp \
                src/ui/audio_out_mac.cpp src/ui/audio_apple.mm src/ui/audio_in_mac.cpp \
                src/ui/session_mac.cpp \
                src/ui/midi_in_apple.cpp src/ui/midi_out_apple.cpp \
                src/xg/model.cpp \
                src/ui/window_mac.mm src/ui/app_mac.cpp src/ui/shot_mac.mm \
                src/gui_mac.cpp

# ПК-редактор (doc/pc-editor.md). Представления те же, что и в Windows;
# окно реализовано на AppKit + Metal (pc_window_mac.mm). imgui_impl_osx здесь не
# используется, так как ввод приходил бы в контекст другого окна
MAC_IMGUI_SRCS := $(IMGUI_CORE) \
                  $(IMGUI_DIR)/backends/imgui_impl_metal.mm
MAC_PC_SRCS    := src/ui/pc_editor.cpp src/ui/pc_window_mac.mm src/ui/xg_ui.cpp \
                  src/ui/file_ask_mac.mm \
                  src/ui/overview.cpp src/ui/fx_editor.cpp src/ui/fx_help.cpp src/ui/part_shapes.cpp \
                  src/ui/master_editor.cpp src/ui/sampling_editor.cpp src/ui/sampling_romwave.cpp src/ui/sampling_presets.cpp src/ui/sampling_library.cpp src/ui/fx_icons.cpp
MAC_PC_OBJS    := $(MAC_IMGUI_SRCS) $(MAC_PC_SRCS)
MAC_PC_OBJS    := $(MAC_PC_OBJS:%.cpp=$(BUILD)/imgui/%.o)
MAC_PC_OBJS    := $(MAC_PC_OBJS:%.mm=$(BUILD)/imgui/%.o)

$(BUILD)/imgui/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

$(BUILD)/imgui/%.o: %.mm
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(IMGUI_FLAGS) -fobjc-arc -c -o $@ $(firstword $^)

MAC_GUI_OBJS := $(MAC_GUI_SRCS:%.cpp=$(BUILD)/%.o)
MAC_GUI_OBJS := $(MAC_GUI_OBJS:%.mm=$(BUILD)/%.o)

$(BUILD)/%.o: %.mm
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -fobjc-arc -c -o $@ $(firstword $^)

# Фронтенд macOS подключает заголовки редактора (fx_editor.h и др.) через app.h,
# которым нужен imgui.h в путях поиска. Та же причина, что и для gui.o в Windows —
# а теперь и для window_mac.mm, поскольку он напрямую подключает app.h
$(BUILD)/src/ui/app_mac.o: CXXFLAGS += $(IMGUI_FLAGS)
$(BUILD)/src/ui/window_mac.o: CXXFLAGS += $(IMGUI_FLAGS)
$(BUILD)/src/gui_mac.o: CXXFLAGS += $(IMGUI_FLAGS)
# src/ui/ рисует через ui/draw_imgui.h, поэтому им нужен imgui.h в путях поиска;
# одно общее правило перекрывает построчные (срабатывает раньше общего ниже)
$(BUILD)/src/ui/%.o: src/ui/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

# --shot рендерит без окна через Metal на macOS (ui/shot_mac.mm): тем же рендерером,
# что и окно, в обычную текстуру, так как drawable у CAMetalLayer имеет флаг framebufferOnly
# и требует вывода на экран. SDL3 остаётся зависимостью только для Linux; запрос её на macOS
# ломал CI-сборку, так как на раннере нет SDL3. shot_mac.mm — Objective-C++, поэтому
# путь к ImGui указан явно, как и для остальных .mm файлов выше.
$(BUILD)/src/ui/shot_mac.o: CXXFLAGS += $(IMGUI_FLAGS)

MAC_FRAMEWORKS += -framework Metal

$(BUILD)/gui$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/smf.o $(MAC_GUI_OBJS) $(MAC_PC_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) $(MAC_FRAMEWORKS)

# ---- VST3-плагин (macOS)
#
# Структура бандла отличается от Windows: бинарник помещается в Contents/MacOS,
# а Contents/Info.plist описывает пакет. Хост открывает его через CFBundle,
# а не dlopen, и вызывает bundleEntry (в конце plugin.cpp).

VST3_DIR  := $(BUILD)/S-MU2000.vst3
VST3_BIN  := $(VST3_DIR)/Contents/MacOS/S-MU2000
VST3_INC  := -I third_party/vst3

VST3_SDK_SRCS := \
	third_party/vst3/pluginterfaces/base/funknown.cpp \
	third_party/vst3/pluginterfaces/base/coreiids.cpp \
	third_party/vst3/pluginterfaces/base/conststringtable.cpp \
	third_party/vst3/pluginterfaces/base/ustring.cpp

PANEL_VIEW_SRCS := src/vst3/view.cpp src/vst3/view_mac.mm
PANEL_SRCS := src/ui/panel.cpp src/ui/layout.cpp src/ui/svg.cpp src/ui/png.cpp src/ui/editor.cpp \
              src/ui/effects.cpp src/xg/model.cpp

VST3_SRCS := src/vst3/plugin.cpp src/vst3/engine.cpp src/vst3/iids.cpp src/vst3/automation.cpp \
             $(PANEL_VIEW_SRCS) $(PANEL_SRCS) $(VST3_SDK_SRCS)
VST3_OBJS := $(VST3_SRCS:%.cpp=$(BUILD)/vst3obj/%.o)
VST3_OBJS := $(VST3_OBJS:%.mm=$(BUILD)/vst3obj/%.o)

$(BUILD)/vst3obj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(VST3_INC) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

$(BUILD)/vst3obj/%.o: %.mm
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(VST3_INC) $(IMGUI_FLAGS) -fobjc-arc -c -o $@ $(firstword $^)

VST3_PANEL := $(VST3_DIR)/Contents/Resources/panel/panel.txt
vst3: $(VST3_BIN) $(VST3_PANEL)

$(VST3_PANEL): $(wildcard art/real/*.png) art/real/panel.txt art/lcdfont.txt
	@mkdir -p $(dir $@)
	@cp -f art/real/*.png art/real/panel.txt $(dir $@)
	@cp -f art/lcdfont.txt $(dir $@)../lcdfont.txt

$(VST3_BIN): $(OBJS) $(BUILD)/src/mu2000.o $(VST3_OBJS) $(MAC_PC_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -bundle -o $@ $^ $(LDFLAGS) $(MAC_FRAMEWORKS)
	@mkdir -p $(VST3_DIR)/Contents/Resources
	@cp -f doc/vst3-readme.txt $(VST3_DIR)/Contents/Resources/README.txt 2>/dev/null || true
	@cp -f LICENSE $(VST3_DIR)/Contents/Resources/LICENSE.txt
	@cp -f NOTICE.txt $(VST3_DIR)/Contents/Resources/NOTICE.txt
	@cp -f packaging/vst3-macos-Info.plist $(VST3_DIR)/Contents/Info.plist
	@printf 'APPL????' > $(VST3_DIR)/Contents/PkgInfo

VST3_INSTALL ?= $(HOME)/Library/Audio/Plug-Ins/VST3

install-vst3: $(VST3_BIN) $(VST3_PANEL)
	rm -rf "$(VST3_INSTALL)/S-MU2000.vst3"
	mkdir -p "$(VST3_INSTALL)"
	cp -r $(VST3_DIR) "$(VST3_INSTALL)/"
	@echo "Установлено: $(VST3_INSTALL)/S-MU2000.vst3"

# ---- CLAP-плагин (macOS)
CLAP_DIR  := $(BUILD)/S-MU2000.clap
CLAP_BIN  := $(CLAP_DIR)/Contents/MacOS/S-MU2000
CLAP_INC  := -I third_party/clap $(VST3_INC)
CLAP_OBJS := $(BUILD)/clapobj/src/clap/plugin.o $(filter-out $(BUILD)/vst3obj/src/vst3/plugin.o,$(VST3_OBJS))

$(BUILD)/clapobj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(CLAP_INC) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

CLAP_PANEL := $(CLAP_DIR)/Contents/Resources/panel/panel.txt

clap: $(CLAP_BIN) $(CLAP_PANEL)

$(CLAP_PANEL): $(wildcard art/real/*.png) art/real/panel.txt art/lcdfont.txt
	@mkdir -p $(dir $@)
	@cp -f art/real/*.png art/real/panel.txt $(dir $@)
	@cp -f art/lcdfont.txt $(dir $@)../lcdfont.txt

$(CLAP_BIN): $(OBJS) $(BUILD)/src/mu2000.o $(CLAP_OBJS) $(MAC_PC_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -bundle -o $@ $^ $(LDFLAGS) $(MAC_FRAMEWORKS)
	@mkdir -p $(CLAP_DIR)/Contents/Resources
	@cp -f LICENSE $(CLAP_DIR)/Contents/Resources/LICENSE.txt
	@cp -f NOTICE.txt $(CLAP_DIR)/Contents/Resources/NOTICE.txt
	@cp -f packaging/clap-macos-Info.plist $(CLAP_DIR)/Contents/Info.plist
	@printf 'BNDL????' > $(CLAP_DIR)/Contents/PkgInfo

CLAP_INSTALL ?= $(HOME)/Library/Audio/Plug-Ins/CLAP

install-clap: $(CLAP_BIN) $(CLAP_PANEL)
	rm -rf "$(CLAP_INSTALL)/S-MU2000.clap"
	mkdir -p "$(CLAP_INSTALL)"
	cp -r $(CLAP_DIR) "$(CLAP_INSTALL)/"
	@echo "Установлено: $(CLAP_INSTALL)/S-MU2000.clap"

# Небольшой хост CLAP для проверки без DAW (src/clap/probe.cpp открывает модуль
# через dlopen, поэтому ему нужен исполняемый файл внутри бандла, а не сам бандл).
$(BUILD)/clapprobe$(EXE): $(BUILD)/clapobj/src/clap/probe.o $(BUILD)/src/smf.o $(BUILD)/src/compat/compat.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

CLAP_MODULE := $(CLAP_DIR)/Contents/MacOS/S-MU2000

clap-probe: $(BUILD)/clapprobe$(EXE) $(CLAP_BIN)
	S_MU2000_ROMS=$(ROMS) $(BUILD)/clapprobe$(EXE) $(CLAP_MODULE) --automation

# Утилита, имитирующая хост VST3 (открывает бандл через CFBundle)
$(BUILD)/vst3probe$(EXE): $(BUILD)/vst3obj/src/vst3/probe.o \
                          $(BUILD)/vst3obj/src/vst3/probe_host_mac.o \
                          $(BUILD)/vst3obj/src/vst3/iids.o \
                          $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/funknown.o \
                          $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/coreiids.o \
                          $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/conststringtable.o \
                          $(BUILD)/vst3obj/third_party/vst3/pluginterfaces/base/ustring.o \
                          $(BUILD)/src/smf.o $(BUILD)/src/compat/compat.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -framework CoreFoundation -framework Cocoa

ROMS ?= roms

probe: $(BUILD)/vst3probe$(EXE) $(VST3_BIN)
	S_MU2000_ROMS=$(ROMS) $(BUILD)/vst3probe$(EXE) $(VST3_DIR)

# ---- Audio Unit v2 (macOS)
AU_DIR := $(BUILD)/S-MU2000.component
AU_BIN := $(AU_DIR)/Contents/MacOS/S-MU2000

AU_SRCS := src/au/plugin.cpp src/au/editor_mac.mm src/vst3/engine.cpp src/vst3/iids.cpp \
           src/vst3/panel_nsview.mm \
           $(PANEL_VIEW_SRCS) $(PANEL_SRCS) $(VST3_SDK_SRCS)
AU_OBJS := $(AU_SRCS:%.cpp=$(BUILD)/vst3obj/%.o)
AU_OBJS := $(AU_OBJS:%.mm=$(BUILD)/vst3obj/%.o)

AU_PANEL := $(AU_DIR)/Contents/Resources/panel/panel.txt

au: $(AU_BIN) $(AU_PANEL)
$(AU_PANEL): $(wildcard art/real/*.png) art/real/panel.txt art/lcdfont.txt
	@mkdir -p $(dir $@)
	@cp -f art/real/*.png art/real/panel.txt $(dir $@)
	@cp -f art/lcdfont.txt $(dir $@)../lcdfont.txt

$(AU_BIN): $(OBJS) $(BUILD)/src/mu2000.o $(AU_OBJS) $(MAC_PC_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -bundle -o $@ $^ $(LDFLAGS) $(MAC_FRAMEWORKS)
	@mkdir -p $(AU_DIR)/Contents/Resources
	@cp -f doc/vst3-readme.txt $(AU_DIR)/Contents/Resources/README.txt 2>/dev/null || true
	@cp -f LICENSE $(AU_DIR)/Contents/Resources/LICENSE.txt
	@cp -f NOTICE.txt $(AU_DIR)/Contents/Resources/NOTICE.txt
	@cp -f packaging/au-macos-Info.plist $(AU_DIR)/Contents/Info.plist
	@printf 'BNDL????' > $(AU_DIR)/Contents/PkgInfo

AU_INSTALL ?= $(HOME)/Library/Audio/Plug-Ins/Components

install-au: $(AU_BIN) $(AU_PANEL)
	rm -rf "$(AU_INSTALL)/S-MU2000.component"
	mkdir -p "$(AU_INSTALL)"
	cp -r $(AU_DIR) "$(AU_INSTALL)/"
	@echo "Установлено: $(AU_INSTALL)/S-MU2000.component"
	@echo "Проверить можно командой: auval -v aumu SMU2 Trbh"

$(BUILD)/aubprobe$(EXE): $(BUILD)/vst3obj/src/au/probe.o $(BUILD)/src/smf.o \
                        $(BUILD)/src/compat/compat.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) -framework AudioToolbox \
		-framework CoreFoundation -lobjc

au-probe: $(BUILD)/aubprobe$(EXE) $(AU_BIN)
	S_MU2000_ROMS=$(ROMS) $(BUILD)/aubprobe$(EXE) $(AU_DIR) --list

check-au: $(BUILD)/aubprobe$(EXE) $(AU_BIN)
	S_MU2000_ROMS=$(ROMS) $(BUILD)/aubprobe$(EXE) $(AU_DIR) --torture

# ---- AUv3-плагин (macOS)
AUV3_APP   := $(BUILD)/S-MU2000.app
AUV3_APPEX := $(AUV3_APP)/Contents/PlugIns/S-MU2000AU.appex
AUV3_BIN   := $(AUV3_APPEX)/Contents/MacOS/S-MU2000AU
AUV3_HOST  := $(AUV3_APP)/Contents/MacOS/S-MU2000

AUV3_SRCS := src/auv3/audio_unit.mm src/auv3/factory.mm src/auv3/view_controller.mm \
             src/vst3/engine.cpp src/vst3/iids.cpp src/vst3/panel_nsview.mm \
             $(PANEL_VIEW_SRCS) $(PANEL_SRCS) $(VST3_SDK_SRCS)
AUV3_OBJS := $(AUV3_SRCS:%.cpp=$(BUILD)/auv3obj/%.o)
AUV3_OBJS := $(AUV3_OBJS:%.mm=$(BUILD)/auv3obj/%.o)

CODESIGN_ID ?= -
AUV3_ROMS ?=

AUV3_FLAGS := -fobjc-arc
AUV3_FW    := -framework Foundation -framework AudioToolbox -framework AVFoundation \
              -framework CoreAudio -framework CoreMIDI -framework Cocoa -framework CoreAudioKit \
              -framework Metal -framework QuartzCore \
              -weak_framework UniformTypeIdentifiers

$(BUILD)/auv3obj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(VST3_INC) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

$(BUILD)/auv3obj/%.o: %.mm
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(VST3_INC) $(IMGUI_FLAGS) $(AUV3_FLAGS) -ObjC++ -c -o $@ $(firstword $^)

AUV3_PANEL := $(AUV3_APPEX)/Contents/Resources/panel/panel.txt

auv3: $(AUV3_HOST) $(BUILD)/autest$(EXE) $(AUV3_PANEL)
ifeq ($(AUV3_ROMS),none)
	@rm -rf $(AUV3_APPEX)/Contents/Resources/roms
	@rm -rf $(AUV3_APPEX)/Contents/Resources/bootcache
	@echo "ROM удалены"
endif
ifneq ($(AUV3_ROMS),)
ifneq ($(AUV3_ROMS),none)
	@rm -rf $(AUV3_APPEX)/Contents/Resources/roms
	@mkdir -p $(AUV3_APPEX)/Contents/Resources
	@cp -R $(AUV3_ROMS) $(AUV3_APPEX)/Contents/Resources/roms
	@echo "ROM добавлены: $(AUV3_ROMS)"
	@rm -rf $(AUV3_APPEX)/Contents/Resources/bootcache
	@tmp=$$(mktemp -d); \
	 HOME=$$tmp S_MU2000_ROMS=$(AUV3_ROMS) $(BUILD)/autest$(EXE) --state $$tmp/state.bin 2>/dev/null; \
	 if [ -d "$$tmp/Library/Application Support/S-MU2000/bootcache" ]; then \
	   mkdir -p $(AUV3_APPEX)/Contents/Resources/bootcache; \
	   cp "$$tmp/Library/Application Support/S-MU2000/bootcache/"*.bin \
	      $(AUV3_APPEX)/Contents/Resources/bootcache/ 2>/dev/null; \
	   echo "Снимок загрузки сохранён: $$(ls $(AUV3_APPEX)/Contents/Resources/bootcache | head -1)"; \
	 else echo "Не удалось создать снимок загрузки (первый запуск займёт больше времени)"; fi; \
	 rm -rf "$$tmp"
endif
endif
	@cp -f packaging/auv3-appex-Info.plist $(AUV3_APPEX)/Contents/Info.plist
	@cp -f packaging/auv3-app-Info.plist $(AUV3_APP)/Contents/Info.plist
	@codesign --force --sign "$(CODESIGN_ID)" --timestamp=none \
	          --entitlements packaging/auv3-appex.entitlements $(AUV3_APPEX)
	@codesign --force --sign "$(CODESIGN_ID)" --timestamp=none \
	          --entitlements packaging/auv3-app.entitlements $(AUV3_APP)
	@echo "Собрано: $(AUV3_APP)"

$(AUV3_PANEL): $(wildcard art/real/*.png) art/real/panel.txt
	@mkdir -p $(dir $@)
	@cp -f art/real/*.png art/real/panel.txt $(dir $@)

$(AUV3_BIN): $(OBJS) $(BUILD)/src/mu2000.o $(AUV3_OBJS) $(MAC_PC_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) $(AUV3_FW) \
	       -e _NSExtensionMain -fapplication-extension
	@cp -f packaging/auv3-appex-Info.plist $(AUV3_APPEX)/Contents/Info.plist

$(AUV3_HOST): $(AUV3_BIN) $(BUILD)/auv3obj/src/auv3/main_app.o
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $(BUILD)/auv3obj/src/auv3/main_app.o $(LDFLAGS) \
	      -framework Cocoa -framework Security
	@cp -f packaging/auv3-app-Info.plist $(AUV3_APP)/Contents/Info.plist
	@mkdir -p $(AUV3_APP)/Contents/Resources
	@cp -f LICENSE $(AUV3_APP)/Contents/Resources/LICENSE.txt
	@cp -f NOTICE.txt $(AUV3_APP)/Contents/Resources/NOTICE.txt

install-auv3: auv3
	rm -rf "$(HOME)/Applications/S-MU2000.app"
	@mkdir -p "$(HOME)/Applications"
	cp -R $(AUV3_APP) "$(HOME)/Applications/"
	@echo "Установлено: $(HOME)/Applications/S-MU2000.app"
	@echo "Запустите один раз, чтобы плагин появился в DAW"

AUV3_APPEX_ID ?= $(shell /usr/libexec/PlistBuddy -c "Print :CFBundleIdentifier" \
                          packaging/auv3-appex-Info.plist 2>/dev/null)
AUV3_SUPPORT   = $(HOME)/Library/Containers/$(AUV3_APPEX_ID)/Data/Library/Application Support/S-MU2000

auv3-roms:
ifneq ($(strip $(AUV3_ROMS)),)
	@test -f "$(AUV3_ROMS)/mu2000_flash.bin" || \
	  { echo "В AUV3_ROMS отсутствует mu2000_flash.bin: $(AUV3_ROMS)"; exit 1; }
	@mkdir -p "$(AUV3_SUPPORT)/roms/dump"
	@cp -f "$(AUV3_ROMS)/mu2000_flash.bin" "$(AUV3_SUPPORT)/roms/"
	@for f in xv364a0.ic49 xv365a0.ic50 xw848a0.ic53 xw849a0.ic54; do \
	   test -f "$(AUV3_ROMS)/dump/$$f" || { echo "Отсутствует dump/$$f"; exit 1; }; \
	   cp -f "$(AUV3_ROMS)/dump/$$f" "$(AUV3_SUPPORT)/roms/dump/"; \
	 done
	@for f in standin/sin-table.bin hd44780u_b04.bin standin/hd44780u_b04.bin; do \
	   test -f "$(AUV3_ROMS)/$$f" && cp -f "$(AUV3_ROMS)/$$f" "$(AUV3_SUPPORT)/roms/$$f"; \
	   true; \
	 done
	@echo "ROM скопированы в: $(AUV3_SUPPORT)/roms"
else
	@echo "AUV3_ROMS не задан. Пример: make auv3-roms AUV3_ROMS=roms"
endif

$(BUILD)/autest$(EXE): $(OBJS) $(BUILD)/src/mu2000.o $(BUILD)/src/smf.o $(AUV3_OBJS) \
                       $(BUILD)/auv3obj/src/auv3/autotest.o $(MAC_PC_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS) $(AUV3_FW)

autest: $(BUILD)/autest$(EXE)

auval3: install-auv3
	@sleep 2
	auval -v aumu SMU3 Trbh

endif # windows / macOS

$(BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c -o $@ $(firstword $^)

# Таблица распределения регистров встроенной периферии генерируется из map() в MAME.
MAME_SH7042 ?= ../MU2000/mame-src/src/devices/cpu/sh/sh7042.cpp

regen:
	$(PYTHON) tools/gen_sh7042_map.py $(MAME_SH7042)

ifeq ($(PLATFORM),windows)
CHECK_PLUGIN := $(BUILD)/vstiprobe$(EXE) $(VSTI_BIN)
endif

check: $(BUILD)/verify$(EXE) $(CHECK_PLUGIN)
	$(BUILD)/verify$(EXE)
ifeq ($(PLATFORM),windows)
	$(BUILD)/vstiprobe$(EXE) $(VSTI_BIN)
endif

# Регрессионные тесты (проверяют, не изменился ли звук после правок)
TEST_EXES := $(BUILD)/verify$(EXE) $(BUILD)/statetest$(EXE) $(BUILD)/render$(EXE) $(BUILD)/xgtest$(EXE) \
             $(BUILD)/samptest$(EXE)

test: $(TEST_EXES)
	SMU_BUILD=$(BUILD) $(PYTHON) tools/run_tests.py $(if $(T),--only $(T),)

test-update: $(TEST_EXES)
	SMU_BUILD=$(BUILD) $(PYTHON) tools/run_tests.py --update $(if $(T),--only $(T),)

$(BUILD)/settings_test$(EXE): tools/test_settings.cpp $(IMGUI_CORE) $(wildcard src/ui/*.h)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -DIMGUI_ENABLE_TEST_ENGINE -I third_party/imgui -o $@ tools/test_settings.cpp $(IMGUI_CORE) $(LDFLAGS)

$(BUILD)/midi_routing_test$(EXE): tools/test_midi_routing.cpp src/ui/midi_router.h src/ui/midi_routes.h src/ui/midi_split.h
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $(firstword $^) $(LDFLAGS)

$(BUILD)/lcdfont_table_test$(EXE): tools/test_lcdfont_table.cpp src/lcdfont.h src/lcdfont_table.h
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $(firstword $^) $(LDFLAGS)

.PHONY: check-lcdfont-table
check-lcdfont-table: $(BUILD)/lcdfont_table_test$(EXE)
	$(PYTHON) tools/gen_lcdfont_table.py --check
	$(WINE) $(BUILD)/lcdfont_table_test$(EXE) art/lcdfont.txt

.PHONY: check-settings
check-settings: $(BUILD)/settings_test$(EXE) $(BUILD)/midi_routing_test$(EXE)
	$(WINE) $(BUILD)/settings_test$(EXE)
	$(WINE) $(BUILD)/midi_routing_test$(EXE)

clean:
	rm -rf $(BUILD)

-include $(shell find $(BUILD) build-ios -name '*.d' 2>/dev/null)

.PHONY: all clean regen check test test-update vst3 install-vst3 probe clap install-clap vsti install-vsti vsti-probe au install-au au-probe check-au

# ---- iOS AUv3 ----------------------------------------------------------------
ifeq ($(PLATFORM),macos)
ifneq ($(filter ios%,$(MAKECMDGOALS)),)

IOS_SDK_NAME ?= iphoneos
IOS_SDK    := $(shell xcrun --sdk $(IOS_SDK_NAME) --show-sdk-path)
IOS_MIN    ?= 17.0
ifeq ($(IOS_SDK_NAME),iphonesimulator)
IOS_TARGET := arm64-apple-ios$(IOS_MIN)-simulator
IOS_ROOT   := build-ios/simulator
else
IOS_TARGET := arm64-apple-ios$(IOS_MIN)
IOS_ROOT   := build-ios/device
endif
IOS_DEBUG ?= 1
ifeq ($(IOS_DEBUG),1)
IOS_OPTFLAGS := -Og -g
IOS_OBJ      := obj-g
else
IOS_OPTFLAGS := -O3
IOS_OBJ      := obj
endif

IOS_BUILD  := $(IOS_ROOT)/$(IOS_OBJ)
IOS_APP    := $(IOS_ROOT)/S-MU2000.app
IOS_APPEX  := $(IOS_APP)/PlugIns/S-MU2000AU.appex
IOS_BIN    := $(IOS_APPEX)/S-MU2000AU

IOS_CXXFLAGS := $(filter-out -mmacosx-version-min=% -O3,$(CXXFLAGS)) $(IOS_OPTFLAGS) \
                -isysroot $(IOS_SDK) -target $(IOS_TARGET)
IOS_FW := -framework Foundation -framework AudioToolbox -framework AVFoundation \
          -framework AVFAudio -framework CoreAudioKit -framework UniformTypeIdentifiers \
          -framework CoreAudio -framework CoreMIDI -framework UIKit -framework Metal \
          -framework QuartzCore -framework CoreGraphics -framework CoreText

IOS_ENGINE_OBJS := $(SRCS:%.cpp=$(IOS_BUILD)/%.o)

IOS_PC_SRCS := src/ui/pc_editor.cpp src/ui/xg_ui.cpp src/ui/overview.cpp \
               src/ui/fx_editor.cpp src/ui/fx_help.cpp src/ui/part_shapes.cpp \
               src/ui/master_editor.cpp src/ui/sampling_editor.cpp \
               src/ui/sampling_romwave.cpp src/ui/sampling_presets.cpp \
               src/ui/sampling_library.cpp src/ui/fx_icons.cpp

IOS_AUV3_SRCS := src/auv3/audio_unit.mm src/auv3/factory_ios.mm \
                 src/auv3/view_controller_ios.mm \
                 src/ui/presenter_ios.mm \
                 src/mu2000.cpp \
                 src/vst3/engine.cpp src/vst3/iids.cpp src/vst3/view.cpp \
                 src/vst3/panel_uiview.mm src/vst3/view_ios.mm src/ui/menu_ios.mm src/ui/pc_window_ios.mm \
                 src/ui/rom_import_ios.mm src/ui/file_ask_ios.mm \
                 $(PANEL_SRCS) $(IOS_PC_SRCS) $(VST3_SDK_SRCS)
IOS_AUV3_OBJS := $(IOS_AUV3_SRCS:%.cpp=$(IOS_BUILD)/%.o)
IOS_AUV3_OBJS := $(IOS_AUV3_OBJS:%.mm=$(IOS_BUILD)/%.o)

IOS_IMGUI_OBJS := $(IMGUI_CORE:%.cpp=$(IOS_BUILD)/%.o) \
                  $(IOS_BUILD)/$(IMGUI_DIR)/backends/imgui_impl_metal.o

$(IOS_BUILD)/$(IMGUI_DIR)/backends/imgui_impl_metal.o: $(IMGUI_DIR)/backends/imgui_impl_metal.mm
	@mkdir -p $(dir $@)
	$(CXX) $(IOS_CXXFLAGS) $(IMGUI_FLAGS) -fobjc-arc -c -o $@ $(firstword $^)

$(IOS_BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(IOS_CXXFLAGS) $(VST3_INC) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

$(IOS_BUILD)/%.o: %.mm
	@mkdir -p $(dir $@)
	$(CXX) $(IOS_CXXFLAGS) $(VST3_INC) $(IMGUI_FLAGS) $(AUV3_FLAGS) -ObjC++ -c -o $@ $(firstword $^)

IOS_ROMS ?=
IOS_APPEX_STAMP := $(IOS_ROOT)/.appex.stamp
IOS_APPEX_PLIST := $(IOS_APPEX)/Info.plist

ifeq ($(IOS_SDK_NAME),iphoneos)
IOS_TEAM_ID    := $(shell $(PYTHON) tools/ios_sign.py team --team "$(TEAM_ID)")
IOS_BUNDLE_ID  := $(shell $(PYTHON) tools/ios_sign.py app-id --team "$(TEAM_ID)")
IOS_APPEX_ID   := $(shell $(PYTHON) tools/ios_sign.py appex-id --team "$(TEAM_ID)")
IOS_IDENTITY   := $(shell $(PYTHON) tools/ios_sign.py identity --team "$(TEAM_ID)")
IOS_CODESIGN_ID := $(if $(IOS_IDENTITY),$(IOS_IDENTITY),-)
.PHONY: FORCE

define IOS_REQUIRE_IDENTITY
	@if [ -n "$(IOS_TEAM_ID)" ] && [ -z "$(IOS_IDENTITY)" ]; then \
	  echo "ios: у команды $(IOS_TEAM_ID) нет сертификата подписи на этом Mac"; \
	  echo "     Xcode - Settings - Accounts - $(IOS_TEAM_ID) - Manage Certificates"; \
	  exit 1; \
	fi
endef

IOS_PROV_DIRS := $(HOME)/Library/Developer/Xcode/UserData/Provisioning\ Profiles $(HOME)/Library/MobileDevice/Provisioning\ Profiles

$(IOS_APP)/embedded.mobileprovision: FORCE
	@prof="$(IOS_PROFILE)"; \
	if [ -z "$$prof" ]; then prof="$(shell $(PYTHON) tools/ios_sign.py profile --which APP --team "$(TEAM_ID)")"; fi; \
	if [ -z "$$prof" ]; then \
	  echo "ios: не найден профиль для $(IOS_BUNDLE_ID)"; \
	  exit 1; \
	fi; \
	if cmp -s "$$prof" $@; then exit 0; fi; \
	cp -f "$$prof" $@; \
	echo "ios: встроен профиль $$(basename "$$prof")"

$(IOS_APPEX)/embedded.mobileprovision: FORCE
	@prof="$(IOS_APPEX_PROFILE)"; \
	if [ -z "$$prof" ]; then prof="$(shell $(PYTHON) tools/ios_sign.py profile --which APPEX --team "$(TEAM_ID)")"; fi; \
	if [ -z "$$prof" ]; then \
	  echo "ios: не найден профиль для $(IOS_APPEX_ID)"; \
	  exit 1; \
	fi; \
	if cmp -s "$$prof" $@; then exit 0; fi; \
	cp -f "$$prof" $@; \
	echo "ios: встроен профиль $$(basename "$$prof") в appex"

$(IOS_ROOT)/app.xcent: $(IOS_APP)/embedded.mobileprovision
	@security cms -D -i $(firstword $^) -o $(IOS_ROOT)/prov.plist
	@/usr/libexec/PlistBuddy -x -c "Print :Entitlements" $(IOS_ROOT)/prov.plist > $@

$(IOS_ROOT)/appex.xcent: $(IOS_APPEX)/embedded.mobileprovision
	@security cms -D -i $(firstword $^) -o $(IOS_ROOT)/prov-appex.plist
	@/usr/libexec/PlistBuddy -x -c "Print :Entitlements" $(IOS_ROOT)/prov-appex.plist > $@

IOS_APP_SIGN_DEPS  := $(IOS_APP)/embedded.mobileprovision $(IOS_ROOT)/app.xcent
IOS_APP_SIGN_FLAGS := --entitlements $(IOS_ROOT)/app.xcent
IOS_APPEX_SIGN_DEPS  := $(IOS_APPEX)/embedded.mobileprovision $(IOS_ROOT)/appex.xcent
IOS_APPEX_SIGN_FLAGS := --entitlements $(IOS_ROOT)/appex.xcent
else
IOS_APP_SIGN_DEPS  :=
IOS_APP_SIGN_FLAGS :=
IOS_APPEX_SIGN_DEPS  :=
IOS_APPEX_SIGN_FLAGS := --entitlements packaging/auv3-ios-appex.entitlements
IOS_CODESIGN_ID := -
endif

$(IOS_APPEX_STAMP): $(IOS_BIN) $(IOS_APPEX_PLIST) ios-auv3-roms $(IOS_APPEX)/art/real/panel.txt $(IOS_APPEX_SIGN_DEPS)
	$(IOS_REQUIRE_IDENTITY)
	@codesign --force --sign "$(IOS_CODESIGN_ID)" --timestamp=none \
	          $(IOS_APPEX_SIGN_FLAGS) $(IOS_APPEX)
	@touch $@

.PHONY: ios-auv3-signed
ios-auv3-signed: $(IOS_APPEX_STAMP)

ios-auv3-roms:
ifneq ($(strip $(IOS_ROMS)),)
	@rm -rf $(IOS_APPEX)/roms
	@cp -R $(IOS_ROMS) $(IOS_APPEX)/roms
	@echo "ROM добавлены: $(IOS_ROMS) -> $(IOS_APPEX)/roms"
endif

$(IOS_APPEX_PLIST): packaging/auv3-ios-appex-Info.plist
	@mkdir -p $(dir $@)
	@cp -f $(firstword $^) $@
	@if [ -n "$(IOS_APPEX_ID)" ] && \
	    [ "$(IOS_APPEX_ID)" != "$$(/usr/libexec/PlistBuddy -c "Print :CFBundleIdentifier" $(firstword $^))" ]; then \
	  /usr/libexec/PlistBuddy -c "Set :CFBundleIdentifier $(IOS_APPEX_ID)" $@; \
	  echo "ios: ID расширения -> $(IOS_APPEX_ID)"; \
	fi

$(IOS_BIN): $(IOS_ENGINE_OBJS) $(IOS_AUV3_OBJS) $(IOS_IMGUI_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(IOS_CXXFLAGS) -o $@ $^ $(IOS_FW) -e _NSExtensionMain -fapplication-extension
	@echo "Собрано: $(IOS_BIN)"

IOS_APP_BIN    := $(IOS_APP)/S-MU2000
IOS_STANDALONE := $(IOS_APP)/Standalone

IOS_GUI_SRCS := src/ui/panel.cpp src/ui/editor.cpp src/ui/effects.cpp \
                src/ui/png.cpp src/ui/layout.cpp src/ui/svg.cpp src/ui/player.cpp \
                src/xg/model.cpp \
                src/ui/window_ios.mm src/ui/app_ios.cpp src/ui/pc_window_ios.mm \
                src/ui/menu_ios.mm src/ui/presenter_ios.mm \
                src/ui/rom_import_ios.mm src/ui/file_ask_ios.mm \
                src/ios/app.mm

IOS_APPLE_PORT_SRCS := src/ui/midi_in_apple.cpp src/ui/midi_out_apple.cpp
IOS_AUDIO_SRCS := src/ui/audio_out_ios.mm src/ui/audio_in_ios.mm \
                  src/ui/audio_apple.mm src/ui/session_ios.mm

IOS_GUI_OBJS := $(IOS_GUI_SRCS:%.cpp=$(IOS_BUILD)/%.o)
IOS_GUI_OBJS := $(IOS_GUI_OBJS:%.mm=$(IOS_BUILD)/%.o)
IOS_APPLE_PORT_OBJS := $(IOS_APPLE_PORT_SRCS:%.cpp=$(IOS_BUILD)/%.o)
IOS_AUDIO_OBJS := $(IOS_AUDIO_SRCS:%.mm=$(IOS_BUILD)/%.o)
IOS_PC_OBJS := $(IOS_PC_SRCS:%.cpp=$(IOS_BUILD)/%.o)

$(IOS_BUILD)/src/ios/app.o: src/ios/app.mm
	@mkdir -p $(dir $@)
	$(CXX) $(IOS_CXXFLAGS) $(IMGUI_FLAGS) -ObjC++ -fobjc-arc -c -o $@ $(firstword $^)

$(IOS_BUILD)/src/ui/window_ios.o: src/ui/window_ios.mm
	@mkdir -p $(dir $@)
	$(CXX) $(IOS_CXXFLAGS) $(IMGUI_FLAGS) -ObjC++ -fobjc-arc -c -o $@ $(firstword $^)

$(IOS_BUILD)/src/ui/app_ios.o: src/ui/app_ios.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(IOS_CXXFLAGS) $(IMGUI_FLAGS) -c -o $@ $(firstword $^)

$(IOS_STANDALONE): $(IOS_GUI_OBJS) $(IOS_APPLE_PORT_OBJS) $(IOS_AUDIO_OBJS) \
                   $(IOS_PC_OBJS) \
                   $(IOS_IMGUI_OBJS) $(IOS_ENGINE_OBJS) \
                   $(IOS_BUILD)/src/mu2000.o $(IOS_BUILD)/src/smf.o
	@mkdir -p $(dir $@)
	$(CXX) $(IOS_CXXFLAGS) -o $@ $^ $(IOS_FW)

$(IOS_BUILD)/src/ios/smoke.o: src/ios/smoke.mm
	@mkdir -p $(dir $@)
	$(CXX) $(IOS_CXXFLAGS) -fobjc-arc -c -o $@ $(firstword $^)

$(IOS_APP_BIN): $(IOS_BUILD)/src/ios/smoke.o $(IOS_BIN)
	@mkdir -p $(dir $@)
	$(CXX) $(IOS_CXXFLAGS) -o $@ $(IOS_BUILD)/src/ios/smoke.o $(IOS_FW)
	$(IOS_REQUIRE_IDENTITY)
	@codesign --force --sign "$(IOS_CODESIGN_ID)" --timestamp=none $(IOS_APP)
	@echo "Тестовый хост: $(IOS_APP)"

$(IOS_APP)/Info.plist: packaging/ios-app-Info.plist
	@mkdir -p $(dir $@)
	@cp -f $(firstword $^) $@
	@if [ -n "$(IOS_BUNDLE_ID)" ] && \
	    [ "$(IOS_BUNDLE_ID)" != "$$(/usr/libexec/PlistBuddy -c "Print :CFBundleIdentifier" $(firstword $^))" ]; then \
	  /usr/libexec/PlistBuddy -c "Set :CFBundleIdentifier $(IOS_BUNDLE_ID)" $@; \
	  echo "ios: ID приложения -> $(IOS_BUNDLE_ID)"; \
	fi

.PHONY: ios ios-team-id ios-sign-info

ios:
	@echo "Цели iOS (SDK: IOS_SDK_NAME=iphoneos (по умолчанию) или iphonesimulator)"
	@echo "  ios-standalone            синтезатор для симулятора"
	@echo "  ios-auv3                  отдельное расширение AUv3"
	@echo "  ios-app                   тестовый хост (офлайн-рендер, проверка appex)"
	@echo "  ios-install               сборка, установка и запуск на симуляторе"
	@echo "  doc/ios-auv3.md — подробная инструкция по сборке и подписи."

ios-team-id:
	@if [ -z "$(TEAM_ID)" ]; then \
	  echo "Использование: make ios-team-id TEAM_ID=ABCDE12345"; \
	  exit 1; \
	fi
	@echo "$(TEAM_ID)" > .ios-team-id
	@echo "ios: команда $(TEAM_ID) записана в .ios-team-id"

ios-sign-info:
	@$(PYTHON) tools/ios_sign.py report --team "$(TEAM_ID)"

.PHONY: ios-app-info ios-install ios-install-sim

ios-app-info: $(IOS_APP)/Info.plist

IOS_SIMULATOR_UDID := $(shell xcrun simctl list devices booted -j 2>/dev/null | \
	python3 -c 'import json,sys; ds=[d for v in json.load(sys.stdin)["devices"].values() for d in v]; print(next((d["udid"] for d in ds if "iPhone" in d["name"]), ds[0]["udid"]) if ds else "")' 2>/dev/null)

ios-install:
	@$(MAKE) --no-print-directory ios-install-sim IOS_SDK_NAME=iphonesimulator

.PHONY: ios-install-sim

ios-install-sim:
	@$(MAKE) --no-print-directory ios-standalone
	@/usr/libexec/PlistBuddy -c "Set :CFBundleExecutable Standalone" $(IOS_APP)/Info.plist
	@codesign --force --sign - --timestamp=none $(IOS_APP)
	@if [ -z "$(IOS_SIMULATOR_UDID)" ]; then \
	  echo "ios: нет запущенного симулятора iPhone"; \
	  exit 1; \
	fi
	@xcrun simctl install "$(IOS_SIMULATOR_UDID)" $(IOS_APP)
	@xcrun simctl launch "$(IOS_SIMULATOR_UDID)" $(shell /usr/libexec/PlistBuddy -c "Print :CFBundleIdentifier" $(IOS_APP)/Info.plist)
	@echo "ios: запущено на $(IOS_SIMULATOR_UDID)"

IOS_PANEL_DIR   := $(IOS_APP)/art/real
IOS_SMOKE_STAMP := $(IOS_ROOT)/.smoke.stamp
IOS_APP_STAMP   := $(IOS_ROOT)/.standalone.stamp

$(IOS_SMOKE_STAMP): $(IOS_APP_BIN) $(IOS_APP)/Info.plist $(IOS_APPEX_STAMP) $(IOS_APP_SIGN_DEPS)
	@/usr/libexec/PlistBuddy -c "Set :CFBundleExecutable S-MU2000" \
	    $(IOS_APP)/Info.plist
	$(IOS_REQUIRE_IDENTITY)
	@codesign --force --sign "$(IOS_CODESIGN_ID)" --timestamp=none $(IOS_APP_SIGN_FLAGS) $(IOS_APP)
	@touch $@

.PHONY: ios-app

ios-app: $(IOS_SMOKE_STAMP)
	@echo "тестовый хост: $(IOS_APP)"

$(IOS_APP_STAMP): $(IOS_STANDALONE) $(IOS_APP)/Info.plist \
                  $(IOS_PANEL_DIR)/panel.txt ios-app-roms $(IOS_APPEX_STAMP) $(IOS_APP_SIGN_DEPS)
	@/usr/libexec/PlistBuddy -c "Set :CFBundleExecutable Standalone" \
	    $(IOS_APP)/Info.plist
	$(IOS_REQUIRE_IDENTITY)
	@codesign --force --sign "$(IOS_CODESIGN_ID)" --timestamp=none $(IOS_APP_SIGN_FLAGS) $(IOS_APP)
	@touch $@

.PHONY: ios-app-stamp

ios-standalone: $(IOS_APP_STAMP)
	@echo "standalone: $(IOS_APP)"

$(IOS_PANEL_DIR)/panel.txt: $(wildcard art/real/*.png) art/real/panel.txt
	@mkdir -p $(dir $@)
	@cp -f art/real/*.png art/real/panel.txt $(dir $@)

.PHONY: ios-panel-art
ios-panel-art: $(IOS_PANEL_DIR)/panel.txt

$(IOS_APPEX)/art/real/panel.txt: $(wildcard art/real/*.png) art/real/panel.txt
	@mkdir -p $(dir $@)
	@cp -f art/real/*.png art/real/panel.txt $(dir $@)

.PHONY: ios-appex-art
ios-appex-art: $(IOS_APPEX)/art/real/panel.txt

ios-app-roms:
ifneq ($(strip $(IOS_ROMS)),)
	@rm -rf $(IOS_APP)/roms
	@cp -R $(IOS_ROMS) $(IOS_APP)/roms
	@echo "ROM добавлены: $(IOS_ROMS) -> $(IOS_APP)/roms"
endif

.PHONY: ios-app-roms ios-app ios-standalone ios-auv3

ios-auv3: $(IOS_BIN) ios-auv3-roms
	@echo "Расширение iOS: $(IOS_APPEX)"

endif # filter ios%,$(MAKECMDGOALS)
else
.PHONY: ios ios-install
ios:
	@echo "Сборка под iOS требует macOS с Xcode."
ios-install:
	@$(MAKE) ios
endif # PLATFORM is macos
