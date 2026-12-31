// T51: URIs, positions and framing of the Language Server Protocol.

#include <ikizama/core/lsp/protocol.h>

#include <gtest/gtest.h>

#include <sstream>

using namespace ikizama::core::lsp;

TEST(ProtocolTests, UrisAndPaths)
{
    EXPECT_EQ(pathToUri("/home/user/my file.iki"), "file:///home/user/my%20file.iki");
    EXPECT_EQ(uriToPath("file:///home/user/my%20file.iki")->generic_string(), "/home/user/my file.iki");
    // Windows: the drive letter, written by VS Code as `c%3A`.
    EXPECT_EQ(uriToPath("file:///c%3A/Users/x/a.iki")->generic_string(), "c:/Users/x/a.iki");
    EXPECT_EQ(pathToUri(std::filesystem::path("C:/Users/x/a.iki")), "file:///C:/Users/x/a.iki");
    // UNC paths: the host is the authority.
    EXPECT_EQ(uriToPath("file://server/share/a.iki")->string(), std::filesystem::path("//server/share/a.iki").string());
    // UTF-8 names.
    const auto unicode = std::filesystem::path(u8"/d/日本.iki");
    EXPECT_EQ(pathToUri(unicode), "file:///d/%E6%97%A5%E6%9C%AC.iki");
    EXPECT_EQ(*uriToPath(pathToUri(unicode)), unicode);
    EXPECT_FALSE(uriToPath("untitled:Untitled-1").has_value());
}

TEST(ProtocolTests, Utf16PositionsInUtf8Text)
{
    const std::string text = "ab\r\n\xF0\x9F\x98\x80x\xC3\xA9y\nlast";
    EXPECT_EQ(utf8Offset(text, 0, 0), 0u);
    EXPECT_EQ(utf8Offset(text, 0, 2), 2u);
    EXPECT_EQ(utf8Offset(text, 0, 9), 2u); // the end of the line, before "\r\n"
    // The emoji counts two code units.
    EXPECT_EQ(utf8Offset(text, 1, 2), 8u);
    EXPECT_EQ(utf8Offset(text, 1, 3), 9u);
    EXPECT_EQ(utf8Offset(text, 1, 4), 11u);
    EXPECT_EQ(utf8Offset(text, 2, 4), text.size());
    EXPECT_EQ(utf8Offset(text, 7, 0), text.size());
}

TEST(ProtocolTests, Framing)
{
    std::ostringstream out;
    writeMessage(out, "{\"a\":1}");
    writeMessage(out, "{}");
    EXPECT_EQ(out.str(), "Content-Length: 7\r\n\r\n{\"a\":1}Content-Length: 2\r\n\r\n{}");

    // Other headers, any case, "\n" alone.
    std::istringstream in(out.str() + "content-type: application/json\ncontent-length: 4\n\nnull");
    EXPECT_EQ(readMessage(in), "{\"a\":1}");
    EXPECT_EQ(readMessage(in), "{}");
    EXPECT_EQ(readMessage(in), "null");
    EXPECT_EQ(readMessage(in), std::nullopt);

    std::istringstream truncated("Content-Length: 10\r\n\r\n{}");
    EXPECT_EQ(readMessage(truncated), std::nullopt);
    std::istringstream malformed("garbage\r\n\r\n");
    EXPECT_THROW(std::ignore = readMessage(malformed), std::runtime_error);
}
