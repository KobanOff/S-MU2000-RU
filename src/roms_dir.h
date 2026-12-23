// license:BSD-3-Clause
//
// Что должно находиться в каталоге ROM и как разместить набор этих файлов на месте.
//
// Два вызывающих модуля, один список, чтобы они не расходились друг с другом:
//
//   src/vst3/engine.cpp   выбирает первый каталог, содержащий полный набор. Этот
//                         движок обслуживает одновременно VST3, AUv2 и AUv3.
//   src/auv3/main_app.mm  копирует набор в собственный каталог Application Support
//                         расширения AUv3 — это единственное место за пределами пакета,
//                         откуда изолированное в песочнице расширение может читать данные.
//
// Образы принадлежат Yamaha, поэтому ни в одну сборку они не входят: пользователь
// использует собственный дамп, а плагин находит его в пользовательском каталоге
// настроек (config_dir() в compat/paths.h). Локальная сборка всё же может вшить
// их в пакет (make auv3 AUV3_ROMS=roms), когда это удобно для разработки.
//
// Намеренно оформлено только в виде заголовочного файла: контейнерное приложение
// AUv3 не компонуется ни с чем, кроме Cocoa, поэтому собственный .cpp потянул бы
// за собой весь эмулятор. std::filesystem не требует отдельной библиотеки ни в одном
// из наборов инструментов проекта (проверено на Apple clang и MinGW-w64, где иначе
// потребовался бы дополнительный флаг -lstdc++fs).

#ifndef S_MU2000_ROMS_DIR_H
#define S_MU2000_ROMS_DIR_H

#pragma once

#include "compat/paths.h"

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace smu2000 {

// Не в глобальной области видимости: этот заголовок включается в плагин, AU и
// контейнерное приложение AUv3, и обычный псевдоним там попал бы во все эти модули
namespace fs = std::filesystem;

// Четыре Wave ROM по 8 МБ в порядке загрузки load_wave(). Массив mu2000::WAVE_ROM_NAMES
// определяется из них, поэтому имена задаются только здесь
inline constexpr const char *const kWaveRomNames[4] = {
	"xv364a0.ic49", "xv365a0.ic50", "xw848a0.ic53", "xw849a0.ic54"
};

// Размеры, на которых настаивает загрузчик (read_file() в src/mu2000.cpp)
inline constexpr unsigned long long kProgramRomBytes = 0x400000;   // 4 МБ
inline constexpr unsigned long long kWaveRomBytes    = 0x800000;   // 8 МБ каждый

// Путь — это путь, а не строка с разделителем внутри. Всё здесь принимает и
// возвращает fs::path; std::string используется только для читаемых человеком сообщений
// (переменная `why`, строки лога, текст окна). Вызывающий код выполняет преобразование
// один раз на границе — из NSURL, из config_dir() — и никогда не пишет разделитель.
inline std::vector<fs::path> roms_required()
{
	std::vector<fs::path> out{ fs::path("mu2000_flash.bin") };
	for (const char *name : kWaveRomNames)
		out.push_back(fs::path("dump") / name);
	return out;
}

// Файлы, которые желательны, но не обязательны. Движок содержит замены для обоих,
// поэтому сообщает об этом в логе и продолжает работу без них (src/vst3/engine.cpp)
inline std::vector<fs::path> roms_optional()
{
	return { fs::path("standin") / "sin-table.bin", fs::path("hd44780u_b04.bin"),
	         fs::path("standin") / "hd44780u_b04.bin" };
}

// Чего не хватает, в порядке списка roms_required(). Пустой список означает, что
// каталог готов к работе. Пути возвращаются относительными, чтобы сообщение можно
// было показать рядом с тем каталогом, к которому оно относится.
//
// Проверки используют коды ошибок без выброса исключений: отсутствующий файл, неверный
// размер и нечитаемый каталог одинаково означают «здесь нет».
inline std::vector<fs::path> roms_missing(const fs::path &dir)
{
	std::vector<fs::path> out;
	if (dir.empty())
		return out;
	for (const fs::path &rel : roms_required()) {
		const bool wave = (rel.parent_path() == fs::path("dump"));
		const unsigned long long want = wave ? kWaveRomBytes : kProgramRomBytes;
		const fs::path path = dir / rel;
		std::error_code ec;
		const bool whole = fs::is_regular_file(path, ec) && !ec &&
		                   fs::file_size(path, ec) == want && !ec;
		if (!whole)
			out.push_back(rel);
	}
	return out;
}

// Истина, когда каталог содержит полный набор. Именно эту проверку использует поиск
// ROM: неполный каталог не должен перекрывать собой полный
inline bool has_roms(const fs::path &dir)
{
	return !dir.empty() && roms_missing(dir).empty();
}

namespace detail {

// Один файл через временное имя. Переименование атомарно, поэтому прерванное
// копирование не оставляет недописанный образ, который последующая проверка размера
// могла бы принять за целый. На входе пути, везде пути; единственная строка здесь —
// понятная человеку причина ошибки, формируемая один раз в точке сбоя.
inline bool copy_file(const fs::path &from, const fs::path &to, std::string &why)
{
	std::error_code ec;
	fs::path tmp = to;
	tmp += ".tmp";

	fs::create_directories(to.parent_path(), ec);
	if (ec) {
		why = "cannot make a directory for " + to.string() + ": " + ec.message();
		return false;
	}
	fs::copy_file(from, tmp, fs::copy_options::overwrite_existing, ec);
	if (ec) {
		const std::string what = ec.message();
		fs::remove(tmp, ec);
		why = "cannot copy " + from.string() + " to " + to.string() + ": " + what;
		return false;
	}
	// Заменяет целевой файл атомарно: читающий поток никогда не увидит недописанный
	// файл, независимо от того, завершилась ли операция с ошибкой или успешно.
	fs::rename(tmp, to, ec);
	if (ec) {
		const std::string what = ec.message();
		fs::remove(tmp, ec);
		why = "cannot copy " + from.string() + " to " + to.string() + ": " + what;
		return false;
	}
	return true;
}

} // namespace detail

// Копирует образы, которые открывает движок, из одного каталога ROM в другой,
// создавая целевой каталог по мере необходимости.
//
// Папка дампа обычно содержит больше файлов, чем нужно (образы банков, патчи,
// программу обновления), поэтому берутся только те файлы, которые читает загрузчик:
// 36 МБ вместо всего дерева каталогов. Возвращает false с причиной в `why`, если
// обязательный файл не удаётся прочитать или записать; необязательные файлы копируются
// при их наличии и пропускаются при отсутствии — так же с ними поступает и движок
//
inline bool install_roms(const fs::path &from, const fs::path &to, std::string &why)
{
	if (!has_roms(from)) {
		why = "not a ROM directory: " + from.string();
		return false;
	}
	std::error_code ec;
	fs::create_directories(to, ec);
	if (ec) {
		why = "cannot make " + to.string() + ": " + ec.message();
		return false;
	}
	for (const fs::path &rel : roms_required())
		if (!detail::copy_file(from / rel, to / rel, why))
			return false;
	for (const fs::path &rel : roms_optional())
		detail::copy_file(from / rel, to / rel, why);   // по возможности
	return true;
}

} // namespace smu2000

#endif // S_MU2000_ROMS_DIR_H
