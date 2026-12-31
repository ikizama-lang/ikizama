#include <ikizama/core/driver/packagedprogram.h>

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/json.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace common = ::ikizama::core::common;
namespace json = ::ikizama::core::common::json;

using namespace ::ikizama::core::driver;

namespace {

// After the VM: the header (JSON, with the sizes of what follows), the program, the libraries, then the footer: the size
// of the header, the size of everything before the footer, its CRC-32, the mark (the integers little-endian).
constexpr std::string_view MARK = "IKZPACK1";
constexpr std::size_t FOOTER_SIZE = 8 + 8 + 4 + 8;

void append(std::vector<std::byte>& bytes, std::uint64_t value, int size)
{
    for (int i = 0; i < size; ++i) {
        bytes.push_back(static_cast<std::byte>(value >> (8 * i)));
    }
}

void append(std::vector<std::byte>& bytes, std::span<const std::byte> more)
{
    bytes.insert(bytes.end(), more.begin(), more.end());
}

std::uint64_t integer(std::span<const std::byte> bytes)
{
    std::uint64_t value = 0;

    for (std::size_t i = 0; i < bytes.size(); ++i) {
        value |= std::to_integer<std::uint64_t>(bytes[i]) << (8 * i);
    }

    return value;
}

bool hasMark(std::span<const std::byte> footer)
{
    return std::memcmp(footer.data() + FOOTER_SIZE - MARK.size(), MARK.data(), MARK.size()) == 0;
}

[[noreturn]] void damaged()
{
    throw std::runtime_error("the program in this executable is damaged");
}

} // namespace

std::vector<std::byte> ikizama::core::driver::packProgram(std::span<const std::byte> vm, const PackagedProgram& program)
{
    if (vm.size() >= FOOTER_SIZE && hasMark(vm.last(FOOTER_SIZE))) {
        throw std::runtime_error("it already has a program");
    }

    auto permissions = json::Value::makeArray();
    auto libraries = json::Value::makeArray();

    for (const auto& permission : program.permissions) {
        permissions.push(permission);
    }

    for (const auto& [name, bytes] : program.libraries) {
        libraries.push(json::Value::makeObject({{"name", name}, {"size", bytes.size()}}));
    }

    const auto header = json::Value::makeObject({{"name", program.name},
                                                 {"version", program.version},
                                                 {"permissions", std::move(permissions)},
                                                 {"program", program.program.size()},
                                                 {"libraries", std::move(libraries)}})
                            .dump();
    std::vector<std::byte> bytes(vm.begin(), vm.end());
    append(bytes, std::as_bytes(std::span(header)));
    append(bytes, program.program);

    for (const auto& library : program.libraries) {
        append(bytes, library.second);
    }

    const auto size = bytes.size() - vm.size();
    const auto checksum = common::crc32(std::span(bytes).subspan(vm.size()));
    append(bytes, header.size(), 8);
    append(bytes, size, 8);
    append(bytes, checksum, 4);
    append(bytes, std::as_bytes(std::span(MARK)));
    return bytes;
}

std::optional<PackagedProgram> ikizama::core::driver::readPackagedProgram(const std::filesystem::path& executable)
{
    std::ifstream in(executable, std::ios::binary | std::ios::ate);
    const auto end = in ? static_cast<std::int64_t>(in.tellg()) : 0;
    std::array<std::byte, FOOTER_SIZE> footer{};

    if (end < static_cast<std::int64_t>(FOOTER_SIZE)) {
        return std::nullopt;
    }

    in.seekg(end - static_cast<std::int64_t>(FOOTER_SIZE));
    in.read(reinterpret_cast<char*>(footer.data()), static_cast<std::streamsize>(FOOTER_SIZE));

    if (!in || !hasMark(footer)) {
        return std::nullopt;
    }

    const std::span<const std::byte> numbers(footer);
    const auto headerSize = integer(numbers.first(8));
    const auto size = integer(numbers.subspan(8, 8));

    if (size > static_cast<std::uint64_t>(end) - FOOTER_SIZE || headerSize > size) {
        damaged();
    }

    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    in.seekg(end - static_cast<std::int64_t>(FOOTER_SIZE + size));
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));

    if (!in || common::crc32(bytes) != integer(numbers.subspan(16, 4))) {
        damaged();
    }

    auto rest = std::span<const std::byte>(bytes);
    const auto take = [&](std::uint64_t count) {
        if (count > rest.size()) {
            damaged();
        }

        const auto part = rest.first(static_cast<std::size_t>(count));
        rest = rest.subspan(part.size());
        return part;
    };
    const auto text = take(headerSize);
    PackagedProgram program;

    try {
        const auto header = json::parse(std::string(reinterpret_cast<const char*>(text.data()), text.size()));
        program.name = header["name"].asString();
        program.version = header["version"].asString();

        for (const auto& permission : header["permissions"].asArray()) {
            program.permissions.push_back(permission.asString());
        }

        const auto part = [&](const json::Value& count) {
            const auto taken = take(static_cast<std::uint64_t>(count.asInteger(-1)));
            return std::vector<std::byte>(taken.begin(), taken.end());
        };
        program.program = part(header["program"]);

        for (const auto& library : header["libraries"].asArray()) {
            program.libraries[library["name"].asString()] = part(library["size"]);
        }
    } catch (const json::ParseError&) {
        damaged();
    }

    return program;
}
