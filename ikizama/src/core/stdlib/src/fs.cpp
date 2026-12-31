// The `fs` module of the standard library (T44b): docs/stdlib.md. Files and folders: the class `fs::File` (a file open
// for reading, writing or appending, closed by `close()` or when it is collected) and the functions that read or
// write a whole file, list, create and remove folders. Each function checks its permissions first (T69: `--allow-read`,
// `--allow-write` of the paths); a file that is missing or that the system refuses is an `error` value (E0521, E0522),
// a file used after `close()` a runtime error (E0520). Text is UTF-8 (E0517 otherwise), read lines end with `\n` or
// `\r\n`, written text is written as it is.

#include "paths.h"
#include "support.h"

#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/platform.h>

#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace fs = std::filesystem;

namespace {

std::string inQuotes(const std::string& path)
{
    return "\"" + path + "\"";
}

// What went wrong: the code and the message of an `error` value, or of the runtime error of a generator (T82).
struct Failure
{
    std::string code;
    std::string message;
};

// A failure of the system: E0521 when the file (or a folder of its path) does not exist, else E0522 with the reason.
Failure failureOf(const std::string& action, const std::string& path, std::error_code error)
{
    if (error == std::errc::no_such_file_or_directory) {
        return Failure{"E0521", "cannot " + action + " " + inQuotes(path) + ": it does not exist"};
    }

    std::string reason = error ? error.message() : "the system refused";

    if (error == std::errc::permission_denied || error == std::errc::operation_not_permitted) {
        reason = "the system denies the access";
    }
    else if (error == std::errc::is_a_directory) {
        reason = "it is a folder";
    }
    else if (error == std::errc::not_a_directory) {
        reason = "a part of the path is not a folder";
    }
    else if (error == std::errc::directory_not_empty) {
        reason = "the folder is not empty";
    }

    return Failure{"E0522", "cannot " + action + " " + inQuotes(path) + ": " + reason};
}

Constant systemError(NativeContext& context, const std::string& action, const std::string& path, std::error_code error)
{
    const auto failure = failureOf(action, path, error);
    return context.makeError(failure.code, failure.message);
}

// The error of a stream that failed to open (errno, set by the C library under the streams).
std::error_code lastError()
{
    return std::error_code(errno, std::generic_category());
}

struct FileData
{
    enum class Mode {
        Read,
        Write,
        Append
    };

    std::string path;
    Mode mode = Mode::Read;
    std::fstream stream;
    bool open = false;
};

FileData& file(const Constant& instance, const char* method)
{
    auto* data = hostData<FileData>(instance);

    if (!data->open) {
        throw NativeError("E0520",
                          std::string("fs::File.") + method + ": the file " + inQuotes(data->path) + " is closed");
    }

    return *data;
}

FileData& reading(const Constant& instance, const char* method)
{
    auto& data = file(instance, method);

    if (data.mode != FileData::Mode::Read) {
        throw NativeError("E0520",
                          std::string("fs::File.") + method + ": the file " + inQuotes(data.path) +
                              " is open for writing, not for reading");
    }

    return data;
}

FileData& writing(const Constant& instance, const char* method)
{
    auto& data = file(instance, method);

    if (data.mode == FileData::Mode::Read) {
        throw NativeError("E0520",
                          std::string("fs::File.") + method + ": the file " + inQuotes(data.path) +
                              " is open for reading, not for writing");
    }

    return data;
}

// Opens a file of the disk: the error value when it cannot be opened (the permission is checked before).
std::optional<Constant> openStream(NativeContext& context,
                                   std::fstream& stream,
                                   const std::string& path,
                                   FileData::Mode mode)
{
    const auto native = pathOf(path);
    std::error_code error;
    const auto status = fs::status(native, error);

    if (mode == FileData::Mode::Read && !fs::exists(status)) {
        return systemError(
            context, "open", path, error ? error : std::make_error_code(std::errc::no_such_file_or_directory));
    }

    if (fs::is_directory(status)) {
        return systemError(context, "open", path, std::make_error_code(std::errc::is_a_directory));
    }

    std::ios::openmode flags = std::ios::binary;

    switch (mode) {
        case FileData::Mode::Read:
            flags |= std::ios::in;
            break;
        case FileData::Mode::Write:
            flags |= std::ios::out | std::ios::trunc;
            break;
        case FileData::Mode::Append:
            // `ate`: the position is the end before the first write too (File.position()).
            flags |= std::ios::out | std::ios::app | std::ios::ate;
            break;
    }

    errno = 0;
    stream.open(native, flags);

    if (!stream.is_open()) {
        auto reason = lastError();

        if (!reason && mode != FileData::Mode::Read &&
            !fs::exists(native.parent_path().empty() ? "." : native.parent_path())) {
            reason = std::make_error_code(std::errc::no_such_file_or_directory);
        }

        return systemError(context, "open", path, reason);
    }

    return std::nullopt;
}

std::optional<Constant> requireFor(NativeContext& context, FileData::Mode mode, const std::string& path)
{
    return context.require(mode == FileData::Mode::Read ? Permission::read(path) : Permission::write(path));
}

// The rest of a stream (at most MAX_STRING_BYTES), or the error.
std::optional<std::string> readRest(std::istream& stream)
{
    std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};

    if (stream.bad()) {
        return std::nullopt;
    }

    stream.clear(stream.rdstate() & ~std::ios::failbit);
    return text;
}

// Text in UTF-8, or the `error` E0517.
Constant textOf(NativeContext& context, const std::string& path, std::string text)
{
    if (const auto invalid = invalidUtf8(text)) {
        return context.makeError(
            "E0517",
            "the file " + inQuotes(path) + " is not UTF-8: invalid byte at position " + std::to_string(*invalid));
    }

    return context.makeString(std::move(text));
}

Constant tooLarge(NativeContext& context, const std::string& path)
{
    return context.makeError(
        "E0522",
        "cannot read " + inQuotes(path) + ": it is larger than " + std::to_string(MAX_STRING_BYTES) + " bytes");
}

// A line without its end (`\n`, `\r\n`), nullopt at the end of the stream. failed is set when the stream fails.
std::optional<std::string> readLine(std::istream& stream, bool& failed)
{
    failed = false;
    std::string line;

    if (!std::getline(stream, line)) {
        failed = stream.bad();
        return std::nullopt;
    }

    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }

    return line;
}

// The lines of a stream as a list<string>, or the error.
Constant readLines(NativeContext& context, std::istream& stream, const std::string& path)
{
    std::vector<Constant> lines;
    std::size_t total = 0;
    bool failed = false;

    while (auto line = readLine(stream, failed)) {
        total += line->size();

        if (total > MAX_STRING_BYTES || lines.size() >= static_cast<std::size_t>(MAX_LIST_LENGTH)) {
            return tooLarge(context, path);
        }

        if (const auto invalid = invalidUtf8(*line)) {
            return context.makeError("E0517",
                                     "the file " + inQuotes(path) + " is not UTF-8: invalid byte in line " +
                                         std::to_string(lines.size() + 1));
        }

        lines.push_back(context.makeString(std::move(*line)));
    }

    if (failed) {
        return systemError(context, "read", path, lastError());
    }

    stream.clear();
    return context.makeList(std::move(lines));
}

// Writes bytes: none, or the error.
Constant writeTo(NativeContext& context, std::ostream& stream, const std::string& path, std::string_view data)
{
    stream.write(data.data(), static_cast<std::streamsize>(data.size()));

    if (!stream) {
        return systemError(context, "write", path, lastError());
    }

    return none();
}

// T82: `file.lines()`: the next line. The generator holds the file: it stays open while one of them is in use.
std::optional<Constant> nextLine(NativeContext& context, FileData& data)
{
    if (!data.open) {
        throw NativeError("E0520", "fs::File.lines: the file " + inQuotes(data.path) + " is closed");
    }

    bool failed = false;
    auto line = readLine(data.stream, failed);

    if (failed) {
        const auto failure = failureOf("read", data.path, lastError());
        throw NativeError(failure.code, failure.message);
    }

    if (!line) {
        data.stream.clear(data.stream.rdstate() & ~std::ios::failbit);
        return std::nullopt;
    }

    if (const auto invalid = invalidUtf8(*line)) {
        throw NativeError("E0517",
                          "the file " + inQuotes(data.path) + " is not UTF-8: invalid byte at position " +
                              std::to_string(*invalid) + " of a line");
    }

    return context.makeString(std::move(*line));
}

// T82: where the next read or write is, in bytes from the start.
void addPositions(NativeClass& klass)
{
    klass.method("position", fn({}, orError(INT)), [](NativeContext& context, Args args) {
        auto& data = file(args[0], "position");
        const bool reads = data.mode == FileData::Mode::Read;

        if (reads) {
            // At the end of the file the stream tells no position until it is cleared.
            data.stream.clear();
        }

        errno = 0;
        const auto position = static_cast<std::streamoff>(reads ? data.stream.tellg() : data.stream.tellp());

        if (position < 0) {
            return systemError(context, "tell the position in", data.path, lastError());
        }

        return scalar(static_cast<ikiint64_t>(position));
    });
    klass.method("seek",
                 fn({INT}, orError(NONE)),
                 [](NativeContext& context, Args args) {
                     auto& data = file(args[0], "seek");
                     const auto position = asInt(args[1]);

                     if (data.mode == FileData::Mode::Append) {
                         throw NativeError("E0520",
                                           "fs::File.seek: the file " + inQuotes(data.path) +
                                               " is open for appending: it is always written at its end");
                     }

                     if (position < 0) {
                         invalidArgument("fs::File.seek: the position " + std::to_string(position) + " is negative");
                     }

                     errno = 0;

                     if (data.mode == FileData::Mode::Read) {
                         data.stream.clear();
                         data.stream.seekg(static_cast<std::streamoff>(position));
                     }
                     else {
                         data.stream.seekp(static_cast<std::streamoff>(position));
                     }

                     if (!data.stream) {
                         return systemError(context, "move the position in", data.path, lastError());
                     }

                     return none();
                 },
                 {"position"});
}

void addFile(NativeModule& module)
{
    auto& klass = module.addClass("File");
    klass.property("path", STRING, [](NativeContext& context, Args args) {
        return context.makeString(hostData<FileData>(args[0])->path);
    });
    klass.method("isOpen", fn({}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(hostData<FileData>(args[0])->open));
    });
    klass.method("readLine", fn({}, Type::unionOf({STRING, NONE, ERROR})), [](NativeContext& context, Args args) {
        auto& data = reading(args[0], "readLine");
        bool failed = false;
        auto line = readLine(data.stream, failed);

        if (!line) {
            if (failed) {
                return systemError(context, "read", data.path, lastError());
            }

            data.stream.clear(data.stream.rdstate() & ~std::ios::failbit);
            return none();
        }

        return textOf(context, data.path, std::move(*line));
    });
    klass.method("readAll", fn({}, orError(STRING)), [](NativeContext& context, Args args) {
        auto& data = reading(args[0], "readAll");
        auto text = readRest(data.stream);

        if (!text) {
            return systemError(context, "read", data.path, lastError());
        }

        if (text->size() > MAX_STRING_BYTES) {
            return tooLarge(context, data.path);
        }

        return textOf(context, data.path, std::move(*text));
    });
    klass.method("readLines", fn({}, orError(STRING_LIST)), [](NativeContext& context, Args args) {
        auto& data = reading(args[0], "readLines");
        return readLines(context, data.stream, data.path);
    });
    klass.method("lines", fn({}, Type::generator(STRING)), [](NativeContext& context, Args args) {
        reading(args[0], "lines");
        const auto data = std::static_pointer_cast<FileData>(hostInstanceOf(args[0])->data());
        return context.makeGenerator([data](NativeContext& context) { return nextLine(context, *data); });
    });
    addPositions(klass);
    // At most count bytes (all the rest without a count), fewer at the end of the file: empty there.
    klass.method("readBytes",
                 fn({OPTIONAL_INT}, orError(BYTES)),
                 [](NativeContext& context, Args args) {
                     auto& data = reading(args[0], "readBytes");

                     if (isNone(args[1])) {
                         auto bytes = readRest(data.stream);

                         if (!bytes) {
                             return systemError(context, "read", data.path, lastError());
                         }

                         if (bytes->size() > MAX_STRING_BYTES) {
                             return tooLarge(context, data.path);
                         }

                         return context.makeBytes(std::move(*bytes));
                     }

                     const auto count = asInt(args[1]);

                     if (count < 0 || static_cast<std::uint64_t>(count) > MAX_STRING_BYTES) {
                         invalidArgument("fs::File.readBytes: the count " + std::to_string(count) +
                                         " is not between 0 and " + std::to_string(MAX_STRING_BYTES));
                     }

                     std::string bytes(static_cast<std::size_t>(count), '\0');
                     data.stream.read(bytes.data(), static_cast<std::streamsize>(count));

                     if (data.stream.bad()) {
                         return systemError(context, "read", data.path, lastError());
                     }

                     bytes.resize(static_cast<std::size_t>(data.stream.gcount()));
                     data.stream.clear(data.stream.rdstate() & ~std::ios::failbit);
                     return context.makeBytes(std::move(bytes));
                 },
                 {{"count", Variant()}});
    klass.method("write",
                 fn({STRING}, orError(NONE)),
                 [](NativeContext& context, Args args) {
                     auto& data = writing(args[0], "write");
                     return writeTo(context, data.stream, data.path, asString(args[1]));
                 },
                 {"text"});
    klass.method("writeLine",
                 fn({STRING}, orError(NONE)),
                 [](NativeContext& context, Args args) {
                     auto& data = writing(args[0], "writeLine");
                     auto line = asString(args[1]);
                     line += '\n';
                     return writeTo(context, data.stream, data.path, line);
                 },
                 {{"text", Variant(RawString())}});
    klass.method("writeBytes",
                 fn({BYTES}, orError(NONE)),
                 [](NativeContext& context, Args args) {
                     auto& data = writing(args[0], "writeBytes");
                     return writeTo(context, data.stream, data.path, asString(args[1]));
                 },
                 {"data"});
    klass.method("flush", fn({}, orError(NONE)), [](NativeContext& context, Args args) {
        auto& data = writing(args[0], "flush");
        data.stream.flush();

        if (!data.stream) {
            return systemError(context, "write", data.path, lastError());
        }

        return none();
    });
    // Closing a closed file does nothing.
    klass.method("close", fn({}, orError(NONE)), [](NativeContext& context, Args args) {
        auto& data = *hostData<FileData>(args[0]);

        if (!data.open) {
            return none();
        }

        data.open = false;
        data.stream.close();

        if (data.stream.fail() && data.mode != FileData::Mode::Read) {
            return systemError(context, "write", data.path, lastError());
        }

        return none();
    });

    const std::pair<const char*, FileData::Mode> opens[] = {
        {"openRead", FileData::Mode::Read},
        {"openWrite", FileData::Mode::Write},
        {"openAppend", FileData::Mode::Append},
    };

    for (const auto& [name, mode] : opens) {
        module.add(name,
                   fn({STRING}, orError(klass.type())),
                   [&klass, mode](NativeContext& context, Args args) {
                       const auto& path = asString(args[0]);

                       if (auto denied = requireFor(context, mode, path)) {
                           return *denied;
                       }

                       auto data = std::make_shared<FileData>();
                       data->path = path;
                       data->mode = mode;

                       if (auto failed = openStream(context, data->stream, path, mode)) {
                           return *failed;
                       }

                       data->open = true;
                       return context.makeInstance(klass, std::move(data));
                   },
                   {"path"});
    }
}

// A function of the whole file: opens it, then gives the stream to action.
template <typename Action>
Constant withFile(NativeContext& context, const RawString& path, FileData::Mode mode, Action action)
{
    if (auto denied = requireFor(context, mode, path)) {
        return *denied;
    }

    std::fstream stream;

    if (auto failed = openStream(context, stream, path, mode)) {
        return *failed;
    }

    return action(stream);
}

Constant readWhole(NativeContext& context, const RawString& path, bool text)
{
    return withFile(context, path, FileData::Mode::Read, [&](std::fstream& stream) {
        auto data = readRest(stream);

        if (!data) {
            return systemError(context, "read", path, lastError());
        }

        if (data->size() > MAX_STRING_BYTES) {
            return tooLarge(context, path);
        }

        return text ? textOf(context, path, std::move(*data)) : context.makeBytes(std::move(*data));
    });
}

Constant writeWhole(NativeContext& context, const RawString& path, FileData::Mode mode, const RawString& data)
{
    return withFile(context, path, mode, [&](std::fstream& stream) {
        auto result = writeTo(context, stream, path, data);

        if (isNone(result)) {
            stream.close();

            if (stream.fail()) {
                return systemError(context, "write", path, lastError());
            }
        }

        return result;
    });
}

// A query that cannot return an error: the permission missing is a runtime error (E0518).
void requireOrThrow(NativeContext& context, const Permission& permission)
{
    if (!context.permissions().allows(permission)) {
        throw NativeError("E0518", permission.deniedMessage());
    }
}

void addQueries(NativeModule& module)
{
    const std::pair<const char*, bool (*)(const fs::file_status&)> queries[] = {
        {"exists",
         [](const fs::file_status& status) {
             return fs::exists(status);
         }},
        {"isFile",
         [](const fs::file_status& status) {
             return fs::is_regular_file(status);
         }},
        {"isDirectory",
         [](const fs::file_status& status) {
             return fs::is_directory(status);
         }},
    };

    for (const auto& [name, query] : queries) {
        module.add(name,
                   fn({STRING}, BOOL),
                   [query](NativeContext& context, Args args) {
                       const auto& path = asString(args[0]);
                       requireOrThrow(context, Permission::read(path));
                       std::error_code error;
                       const auto status = fs::status(pathOf(path), error);
                       return scalar(static_cast<ikibool_t>(query(status)));
                   },
                   {"path"});
    }

    module.add("size",
               fn({STRING}, orError(INT)),
               [](NativeContext& context, Args args) {
                   const auto& path = asString(args[0]);

                   if (auto denied = context.require(Permission::read(path))) {
                       return *denied;
                   }

                   std::error_code error;
                   const auto native = pathOf(path);

                   if (fs::is_directory(native, error)) {
                       return systemError(
                           context, "read the size of", path, std::make_error_code(std::errc::is_a_directory));
                   }

                   const auto size = fs::file_size(native, error);

                   if (error) {
                       return systemError(context, "read the size of", path, error);
                   }

                   return scalar(static_cast<ikiint64_t>(size));
               },
               {"path"});
    module.add("list",
               fn({STRING}, orError(STRING_LIST)),
               [](NativeContext& context, Args args) {
                   const auto& path = asString(args[0]);

                   if (auto denied = context.require(Permission::read(path))) {
                       return *denied;
                   }

                   std::error_code error;
                   std::vector<RawString> names;

                   for (fs::directory_iterator it(pathOf(path), error), end; !error && it != end; it.increment(error)) {
                       names.push_back(utf8Of(it->path().filename()));
                   }

                   if (error) {
                       return systemError(context, "list", path, error);
                   }

                   std::sort(names.begin(), names.end());
                   return makeStringList(context, names);
               },
               {"path"});
}

void addChanges(NativeModule& module)
{
    module.add("createDirectory",
               fn({STRING}, orError(NONE)),
               [](NativeContext& context, Args args) {
                   const auto& path = asString(args[0]);

                   if (auto denied = context.require(Permission::write(path))) {
                       return *denied;
                   }

                   std::error_code error;
                   const auto native = pathOf(path);
                   fs::create_directories(native, error);

                   if (!error && !fs::is_directory(native, error)) {
                       error = std::make_error_code(std::errc::file_exists);
                   }

                   if (error) {
                       if (error == std::errc::file_exists || error == std::errc::not_a_directory) {
                           return context.makeError(
                               "E0522",
                               "cannot create the folder " + inQuotes(path) + ": a file of its path is not a folder");
                       }

                       return systemError(context, "create the folder", path, error);
                   }

                   return none();
               },
               {"path"});
    module.add("remove",
               fn({STRING}, orError(NONE)),
               [](NativeContext& context, Args args) {
                   const auto& path = asString(args[0]);

                   if (auto denied = context.require(Permission::write(path))) {
                       return *denied;
                   }

                   std::error_code error;

                   if (!fs::remove(pathOf(path), error)) {
                       return systemError(context,
                                          "remove",
                                          path,
                                          error ? error : std::make_error_code(std::errc::no_such_file_or_directory));
                   }

                   return none();
               },
               {"path"});
    module.add("removeAll",
               fn({STRING}, orError(INT)),
               [](NativeContext& context, Args args) {
                   const auto& path = asString(args[0]);

                   if (auto denied = context.require(Permission::write(path))) {
                       return *denied;
                   }

                   std::error_code error;
                   const auto removed = fs::remove_all(pathOf(path), error);

                   if (error) {
                       return systemError(context, "remove", path, error);
                   }

                   return scalar(static_cast<ikiint64_t>(removed));
               },
               {"path"});
    module.add("rename",
               fn({STRING, STRING}, orError(NONE)),
               [](NativeContext& context, Args args) {
                   const auto& from = asString(args[0]);
                   const auto& to = asString(args[1]);

                   if (auto denied = context.require(Permission::write(from))) {
                       return *denied;
                   }

                   if (auto denied = context.require(Permission::write(to))) {
                       return *denied;
                   }

                   std::error_code error;
                   fs::rename(pathOf(from), pathOf(to), error);

                   if (error) {
                       return systemError(context, "rename", from, error);
                   }

                   return none();
               },
               {"from", "to"});
    module.add("copy",
               fn({STRING, STRING}, orError(NONE)),
               [](NativeContext& context, Args args) {
                   const auto& from = asString(args[0]);
                   const auto& to = asString(args[1]);

                   if (auto denied = context.require(Permission::read(from))) {
                       return *denied;
                   }

                   if (auto denied = context.require(Permission::write(to))) {
                       return *denied;
                   }

                   std::error_code error;
                   const auto source = pathOf(from);

                   if (fs::is_directory(source, error)) {
                       return systemError(context, "copy", from, std::make_error_code(std::errc::is_a_directory));
                   }

                   fs::copy_file(source, pathOf(to), fs::copy_options::overwrite_existing, error);

                   if (error) {
                       return systemError(context, "copy", from, error);
                   }

                   return none();
               },
               {"from", "to"});
}

// T82: the entries of a folder, sorted by name.
std::vector<fs::path> entriesOf(const fs::path& folder, std::error_code& error)
{
    std::vector<std::pair<std::string, fs::path>> named;

    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        named.emplace_back(utf8Of(it->path().filename()), it->path());
    }

    // Windows has an error of its own for the entries of a file.
    if (std::error_code ignored; error && fs::is_regular_file(folder, ignored)) {
        error = std::make_error_code(std::errc::not_a_directory);
    }

    std::sort(named.begin(), named.end());
    std::vector<fs::path> entries;

    for (auto& entry : named) {
        entries.push_back(std::move(entry.second));
    }

    return entries;
}

bool isMissing(std::error_code error)
{
    return error == std::errc::no_such_file_or_directory || error == std::errc::not_a_directory;
}

// T82: the paths inside a folder, at every level: a folder, then what is in it. With a pattern only the ones that match,
// entering only the folders where something can. The links to folders are never entered: they can lead outside of what
// the program may read, and around in a circle.
Constant walk(NativeContext& context, const std::string& folder, const PathPattern* pattern)
{
    struct Entry
    {
        fs::path path;
        std::string shown;
        PathPattern::States states;
    };

    std::vector<RawString> found;
    // The next one at the end.
    std::vector<Entry> pending;
    const auto enter = [&](const fs::path& path, const std::string& shown, const PathPattern::States& states) {
        std::error_code error;
        const auto entries = entriesOf(path, error);

        for (auto it = entries.rbegin(); !error && it != entries.rend(); ++it) {
            const auto name = utf8Of(it->filename());
            pending.push_back(
                Entry{*it, joinPaths(shown, name), pattern ? pattern->next(states, name) : PathPattern::States()});
        }

        return error;
    };

    if (const auto error =
            enter(pathOf(folder.empty() ? "." : folder), folder, pattern ? pattern->start() : PathPattern::States())) {
        // Nothing there matches a pattern.
        return pattern && isMissing(error) ? context.makeList({}) : systemError(context, "list", folder, error);
    }

    while (!pending.empty()) {
        context.countSteps(1);
        const auto entry = std::move(pending.back());
        pending.pop_back();

        if (!pattern || pattern->matched(entry.states)) {
            found.push_back(entry.shown);
        }

        if (found.size() > static_cast<std::size_t>(MAX_LIST_LENGTH)) {
            return context.makeError("E0522",
                                     "cannot list " + inQuotes(folder) + ": there are more than " +
                                         std::to_string(MAX_LIST_LENGTH) + " files and folders");
        }

        std::error_code error;

        if ((pattern && !pattern->goesOn(entry.states)) || !fs::is_directory(fs::symlink_status(entry.path, error))) {
            continue;
        }

        // A folder removed in the meantime has nothing in it.
        if (error = enter(entry.path, entry.shown, entry.states); error && !isMissing(error)) {
            return systemError(context, "list", entry.shown, error);
        }
    }

    return makeStringList(context, found);
}

Constant glob(NativeContext& context, const std::string& written)
{
    if (written.empty()) {
        invalidArgument("fs::glob: the pattern is empty");
    }

    // The folder to start from: the elements before the first one with a wildcard.
    const auto elements = pathElements(written);
    const auto first = std::find_if(
        elements.begin(), elements.end(), [](std::string_view element) { return !isPlainElement(element); });

    if (first == elements.end()) {
        if (auto denied = context.require(Permission::read(written))) {
            return *denied;
        }

        std::error_code error;
        return makeStringList(
            context, fs::exists(pathOf(written), error) ? std::vector<RawString>{written} : std::vector<RawString>{});
    }

    auto folder = pathRoot(written);

    for (auto it = elements.begin(); it != first; ++it) {
        folder = joinPaths(folder, *it);
    }

    if (std::find(first, elements.end(), "..") != elements.end()) {
        invalidArgument("fs::glob: the pattern " + quote(written) + " has a `..` after a wildcard");
    }

    const PathPattern pattern("fs::glob", std::vector<std::string_view>(first, elements.end()));

    if (auto denied = context.require(Permission::read(folder.empty() ? "." : folder))) {
        return *denied;
    }

    return walk(context, folder, &pattern);
}

// T82: copies a file, a link (as a link) or a folder with everything in it; the number of files and folders copied. The
// links are not followed, and a link in the place of a copy is replaced, not written through: they can lead outside of
// what the program may read or write. The error is of the path given back in failed.
std::int64_t copyTree(
    NativeContext& context, const fs::path& from, const fs::path& to, fs::path& failed, std::error_code& error)
{
    struct Pending
    {
        fs::path from;
        fs::path to;
        bool inside;
    };

    std::int64_t copied = 0;
    std::vector<Pending> pending{{from, to, false}};

    while (!pending.empty()) {
        context.countSteps(1);
        const auto item = std::move(pending.back());
        pending.pop_back();
        failed = item.from;
        const auto status = fs::symlink_status(item.from, error);

        if (error) {
            return copied;
        }

        std::error_code ignored;

        if (item.inside && fs::is_symlink(fs::symlink_status(item.to, ignored))) {
            fs::remove(item.to, error);

            if (error) {
                failed = item.to;
                return copied;
            }
        }

        if (fs::is_directory(status)) {
            fs::create_directory(item.to, error);

            if (error) {
                failed = item.to;
                return copied;
            }

            const auto entries = entriesOf(item.from, error);

            if (error) {
                return copied;
            }

            for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
                pending.push_back({*it, item.to / it->filename(), true});
            }
        }
        else if (fs::is_symlink(status)) {
            fs::copy_symlink(item.from, item.to, error);
        }
        else if (fs::is_regular_file(status)) {
            fs::copy_file(item.from, item.to, fs::copy_options::overwrite_existing, error);
        }
        else {
            // A pipe, a device.
            error = std::make_error_code(std::errc::not_supported);
        }

        if (error) {
            return copied;
        }

        ++copied;
    }

    return copied;
}

// Whether a path is a folder or something in it, their links resolved.
bool isInside(const fs::path& path, const fs::path& folder)
{
    std::error_code error;
    const auto inner = fs::weakly_canonical(path, error);
    const auto outer = error ? fs::path() : fs::weakly_canonical(folder, error);

    if (error) {
        return false;
    }

    return std::mismatch(outer.begin(), outer.end(), inner.begin(), inner.end()).first == outer.end();
}

Constant copyAll(NativeContext& context, const std::string& from, const std::string& to)
{
    if (auto denied = context.require(Permission::read(from))) {
        return *denied;
    }

    if (auto denied = context.require(Permission::write(to))) {
        return *denied;
    }

    std::error_code error;
    // The link given is followed (its permission is the one of the place where it leads), not the ones inside.
    const auto source = fs::canonical(pathOf(from), error);

    if (error) {
        return systemError(context, "copy", from, error);
    }

    if (isInside(pathOf(to), source)) {
        return context.makeError("E0522",
                                 "cannot copy " + inQuotes(from) + ": " + inQuotes(to) + " is the same or inside it");
    }

    fs::path failed;
    const auto copied = copyTree(context, source, pathOf(to), failed, error);

    if (error) {
        return systemError(context, "copy", failed == source ? from : utf8Of(failed), error);
    }

    return scalar(static_cast<ikiint64_t>(copied));
}

// A name that nobody else has: 16 hexadecimal digits.
std::string randomName(NativeContext& context)
{
    std::uint64_t bits = 0;

    if (auto* determinism = context.determinism()) {
        bits = determinism->random();
    }
    else if (!platform::randomBytes(&bits, sizeof(bits))) {
        throw NativeError("E0508", "fs: the system gives no random numbers");
    }

    std::string name;

    for (int shift = 60; shift >= 0; shift -= 4) {
        name += "0123456789abcdef"[(bits >> shift) & 0xF];
    }

    return name;
}

// T82: to another disk, where the system cannot rename: a copy next to the destination takes its name once it is
// complete, then the original goes.
std::error_code moveToOtherDisk(NativeContext& context, const fs::path& from, const fs::path& to)
{
    auto partial = to;
    partial += pathOf(".partial-" + randomName(context));
    std::error_code error;
    std::error_code ignored;
    fs::path failed;

    try {
        copyTree(context, from, partial, failed, error);
    } catch (...) {
        // Interrupted.
        fs::remove_all(partial, ignored);
        throw;
    }

    if (!error) {
        fs::rename(partial, to, error);
    }

    if (error) {
        fs::remove_all(partial, ignored);
        return error;
    }

    fs::remove_all(from, error);
    return error;
}

Constant createTemporary(NativeContext& context, const std::string& prefix, const std::string& suffix, bool folder)
{
    for (const auto& part : {prefix, suffix}) {
        if (part.find_first_of(std::string("/\\:\0", 4)) != std::string::npos) {
            invalidArgument(std::string("fs::createTemp") + (folder ? "Directory" : "File") + ": " + quote(part) +
                            " is not a part of a name");
        }
    }

    std::error_code error;
    const auto temporary = fs::temp_directory_path(error);

    if (error) {
        return context.makeError("E0522", "there is no folder for the temporary files: " + error.message());
    }

    if (auto denied = context.require(Permission::write(utf8Of(temporary)))) {
        return *denied;
    }

    // In a deterministic run the names are the same ones each time: the next one until one is free.
    for (;;) {
        context.countSteps(1);
        const auto path = temporary / pathOf(prefix + randomName(context) + suffix);
        error = folder ? platform::createNewFolder(path) : platform::createNewFile(path);

        if (!error) {
            return context.makeString(utf8Of(path));
        }

        if (error != std::errc::file_exists) {
            return systemError(context, folder ? "create the folder" : "create", utf8Of(path), error);
        }
    }
}

// T82.
void addTrees(NativeModule& module)
{
    module.add("walk",
               fn({STRING}, orError(STRING_LIST)),
               [](NativeContext& context, Args args) {
                   const auto& path = asString(args[0]);

                   if (auto denied = context.require(Permission::read(path))) {
                       return *denied;
                   }

                   return walk(context, path, nullptr);
               },
               {"path"});
    module.add("glob",
               fn({STRING}, orError(STRING_LIST)),
               [](NativeContext& context, Args args) { return glob(context, asString(args[0])); },
               {"pattern"});
    module.add("modifiedAt",
               fn({STRING}, orError(INT)),
               [](NativeContext& context, Args args) {
                   const auto& path = asString(args[0]);

                   if (auto denied = context.require(Permission::read(path))) {
                       return *denied;
                   }

                   std::error_code error;
                   const auto time = platform::modifiedAt(pathOf(path), error);
                   return time ? scalar(ikiint64_t{*time}) : systemError(context, "read the date of", path, error);
               },
               {"path"});
    module.add("move",
               fn({STRING, STRING}, orError(NONE)),
               [](NativeContext& context, Args args) {
                   const auto& from = asString(args[0]);
                   const auto& to = asString(args[1]);

                   for (const auto& path : {from, to}) {
                       if (auto denied = context.require(Permission::write(path))) {
                           return *denied;
                       }
                   }

                   std::error_code error;
                   fs::rename(pathOf(from), pathOf(to), error);

                   if (error == std::errc::cross_device_link) {
                       error = moveToOtherDisk(context, pathOf(from), pathOf(to));
                   }

                   return error ? systemError(context, "move", from, error) : none();
               },
               {"from", "to"});
    module.add("copyAll",
               fn({STRING, STRING}, orError(INT)),
               [](NativeContext& context, Args args) { return copyAll(context, asString(args[0]), asString(args[1])); },
               {"from", "to"});
    module.add("createTempFile",
               fn({STRING, STRING}, orError(STRING)),
               [](NativeContext& context, Args args) {
                   return createTemporary(context, asString(args[0]), asString(args[1]), false);
               },
               {{"prefix", Variant(RawString())}, {"suffix", Variant(RawString())}});
    module.add("createTempDirectory",
               fn({STRING}, orError(STRING)),
               [](NativeContext& context, Args args) { return createTemporary(context, asString(args[0]), "", true); },
               {{"prefix", Variant(RawString())}});
}

} // namespace

void ikizama::core::stdlib::support::addFs(NativeRegistry& registry)
{
    auto& module = registry.module("fs");
    addFile(module);
    module.add("readFile",
               fn({STRING}, orError(STRING)),
               [](NativeContext& context, Args args) { return readWhole(context, asString(args[0]), true); },
               {"path"});
    module.add("readBytes",
               fn({STRING}, orError(BYTES)),
               [](NativeContext& context, Args args) { return readWhole(context, asString(args[0]), false); },
               {"path"});
    module.add("readLines",
               fn({STRING}, orError(STRING_LIST)),
               [](NativeContext& context, Args args) {
                   const auto& path = asString(args[0]);
                   return withFile(context, path, FileData::Mode::Read, [&](std::fstream& stream) {
                       return readLines(context, stream, path);
                   });
               },
               {"path"});
    module.add("writeFile",
               fn({STRING, STRING}, orError(NONE)),
               [](NativeContext& context, Args args) {
                   return writeWhole(context, asString(args[0]), FileData::Mode::Write, asString(args[1]));
               },
               {"path", "text"});
    module.add("writeBytes",
               fn({STRING, BYTES}, orError(NONE)),
               [](NativeContext& context, Args args) {
                   return writeWhole(context, asString(args[0]), FileData::Mode::Write, asString(args[1]));
               },
               {"path", "data"});
    module.add("appendFile",
               fn({STRING, STRING}, orError(NONE)),
               [](NativeContext& context, Args args) {
                   return writeWhole(context, asString(args[0]), FileData::Mode::Append, asString(args[1]));
               },
               {"path", "text"});
    module.add("appendBytes",
               fn({STRING, BYTES}, orError(NONE)),
               [](NativeContext& context, Args args) {
                   return writeWhole(context, asString(args[0]), FileData::Mode::Append, asString(args[1]));
               },
               {"path", "data"});
    module.add("writeLines",
               fn({STRING, STRING_LIST}, orError(NONE)),
               [](NativeContext& context, Args args) {
                   const auto& path = asString(args[0]);
                   return withFile(context, path, FileData::Mode::Write, [&](std::fstream& stream) {
                       for (const auto& line : asList(args[1])) {
                           stream << asString(line) << '\n';
                       }

                       stream.close();
                       return stream ? none() : systemError(context, "write", path, lastError());
                   });
               },
               {"path", "lines"});
    addTrees(module);
    addQueries(module);
    addChanges(module);
}
