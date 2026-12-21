#include <algorithm>
#include <array>
#include <cstdint>
#include <future>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <iomanip>

#include "CRC32.hpp"
#include "IO.hpp"

namespace {

/// @brief Число всех комбинаций четырех байт: 2^32.
/// uint64_t нужен, чтобы сдвиг 1 << 32 не переполнил 32-битный тип
constexpr uint64_t searchSpace = uint64_t{1} << 32;

/// @brief Результат поиска в одном поддиапазоне
/// @details found показывает, найдено ли совпадение,
/// value содержит подходящие четыре байта, если found == true
struct SearchResult {
  bool found;
  uint32_t value;
};

/// @brief Переводит число в четыре байта
/// @details Побайтовое представление uint32_t копируется через char*,
/// так как char может обращаться к представлению любого объекта
/// @param value число, которое нужно записать в четыре байта
/// @return массив из четырех байт в системном порядке следования
std::array<char, 4> toBytes(uint32_t value) {
  std::array<char, 4> bytes{};
  std::copy_n(reinterpret_cast<const char *>(&value), sizeof(value),
              bytes.begin());
  return bytes;
}

/**
 * @brief Ищет подходящие четыре байта в поддиапазоне [begin, end)
 * @details CRC32 вычисляется только для четырех байт: состояние префикса
 * prefixState передается третьим аргументом crc32 (в CRC32.hpp этот
 * параметр назван prev), поэтому весь файл пересчитывать не нужно
 * @param begin начало поддиапазона
 * @param end конец поддиапазона (не включается)
 * @param prefixState внутреннее состояние CRC32 после префикса
 * @param targetCrc CRC32 исходного файла
 * @return флаг успеха и найденное значение
 */
SearchResult searchRange(uint64_t begin, uint64_t end, uint32_t prefixState,
                         uint32_t targetCrc) {
  for (uint64_t i = begin; i < end; ++i) {
    const auto suffix = toBytes(static_cast<uint32_t>(i));
    if (crc32(suffix.data(), suffix.size(), prefixState) == targetCrc) {
      return {true, static_cast<uint32_t>(i)};
    }
  }
  return {false, 0};
}

/**
 * @brief Формирует новый вектор с тем же CRC32, добавляя в конец оригинального
 * строку injection и дополнительные четыре байта
 * @details Диапазон возможных значений четырех байт разбивается на
 * поддиапазоны по числу аппаратных потоков. Каждый поток ищет в своем
 * поддиапазоне и возвращает результат через promise/future,
 * общих изменяемых данных нет
 * @param original оригинальный вектор
 * @param injection произвольная строка, которая будет добавлена после данных
 * оригинального вектора
 * @return новый вектор
 */
std::vector<char> hack(const std::vector<char> &original,
                       const std::string &injection) {
  const uint32_t targetCrc = crc32(original.data(), original.size());

  std::vector<char> prefix(original.size() + injection.size());
  auto it = std::copy(original.begin(), original.end(), prefix.begin());
  std::copy(injection.begin(), injection.end(), it);

  const uint32_t prefixState = ~crc32(prefix.data(), prefix.size());

  unsigned threadsCount = std::thread::hardware_concurrency();
  if (threadsCount == 0) {
    threadsCount = 1;
  }

  std::vector<std::thread> threads;
  std::vector<std::future<SearchResult>> futures;
  threads.reserve(threadsCount);
  futures.reserve(threadsCount);

  for (unsigned t = 0; t < threadsCount; ++t) {
    const uint64_t begin = searchSpace * t / threadsCount;
    const uint64_t end = searchSpace * (t + 1) / threadsCount;

    std::promise<SearchResult> promise;
    futures.push_back(promise.get_future());
    threads.emplace_back([begin, end, prefixState, targetCrc,
                          promise = std::move(promise)]() mutable {
      promise.set_value(searchRange(begin, end, prefixState, targetCrc));
    });
  }

  for (auto &thread : threads) {
    thread.join();
  }

  for (auto &future : futures) {
    const SearchResult result = future.get();
    if (result.found) {
      std::vector<char> output = prefix;
      const auto suffix = toBytes(result.value);
      output.insert(output.end(), suffix.begin(), suffix.end());
 
      std::cout << "Success\n"
                << "Target CRC32: 0x" << std::hex << std::uppercase
                << std::setw(8) << std::setfill('0') << targetCrc << '\n'
                << "Result CRC32: 0x" << std::setw(8) << std::setfill('0')
                << crc32(output.data(), output.size()) << '\n'
                << "Patch bytes (hex): ";
      for (char b : suffix) {
        std::cout << std::setw(2) << std::setfill('0')
                  << static_cast<unsigned>(static_cast<unsigned char>(b)) << ' ';
      }
      std::cout << std::dec << '\n';
 
      return output;
    }
  }

  throw std::logic_error("Can't hack");
}

}  // namespace

int main(int argc, char **argv) {
  if (argc != 3) {
    std::cerr << "Call with two args: " << argv[0]
              << " <input file> <output file>\n";
    return 1;
  }

  try {
    const std::vector<char> data = readFromFile(argv[1]);
    const std::vector<char> badData = hack(data, "He-he-he");
    writeToFile(argv[2], badData);
  } catch (std::exception &ex) {
    std::cerr << ex.what() << '\n';
    return 2;
  }
  return 0;
}
