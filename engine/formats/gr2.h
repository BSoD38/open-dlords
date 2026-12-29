#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::formats {

// A Granny file (.gr2): sections of data that point into one another. The file describes its own
// structures, so its data is read by the names of their members.
class Gr2File {
public:
    struct Location {
        std::uint32_t section = 0;
        std::uint32_t offset = 0;

        auto operator<=>(const Location&) const = default;
        Location operator+(std::size_t bytes) const { return {section, offset + static_cast<std::uint32_t>(bytes)}; }
    };

    enum class Compression : std::uint32_t { None = 0, Oodle0 = 1, Oodle1 = 2 };

    struct Section {
        Compression compression = Compression::None;
        std::uint32_t alignment = 0;
        std::vector<std::byte> data; // decompressed
    };

    static constexpr std::size_t max_sections = 32;
    static constexpr std::size_t max_decompressed_size = std::size_t{256} << 20;

    static Gr2File parse(std::span<const std::byte> file);
    // The CRC-32 stored in the file's header, and the one computed over the file's bytes.
    static std::uint32_t stored_checksum(std::span<const std::byte> file);
    static std::uint32_t checksum(std::span<const std::byte> file);

    std::uint32_t tag = 0; // the revision of Granny's structures that the data follows
    Location root_type;
    Location root;
    std::vector<Section> sections;

    std::span<const std::byte> bytes(Location location, std::size_t size) const;
    // The target of the pointer stored at `location`. Empty when the pointer is null.
    std::optional<Location> pointer(Location location) const;
    std::string text(Location location) const;

private:
    struct Pointer {
        std::uint32_t from = 0;
        Location to;
    };

    std::vector<std::vector<Pointer>> pointers_; // pointer fixups of each section, sorted by `from`
};

enum class Gr2Kind : std::uint32_t {
    Inline = 1,
    Reference = 2,
    ReferenceToArray = 3,
    ArrayOfReferences = 4,
    VariantReference = 5,
    ReferenceToVariantArray = 7,
    String = 8,
    Transform = 9,
    Real32 = 10,
    Int8 = 11,
    UInt8 = 12,
    BinormalInt8 = 13,
    NormalUInt8 = 14,
    Int16 = 15,
    UInt16 = 16,
    BinormalInt16 = 17,
    NormalUInt16 = 18,
    Int32 = 19,
    UInt32 = 20,
    Real16 = 21,
    EmptyReference = 22,
};

std::string_view name_of(Gr2Kind kind);
bool is_number(Gr2Kind kind);

struct Gr2Member {
    Gr2Kind kind{};
    std::string name;
    std::optional<Gr2File::Location> type; // type of the value that the member holds or points to
    std::uint32_t count = 1;            // number of elements stored inline in the object
    std::uint32_t offset = 0;           // offset of the first element from the object's start
    std::uint32_t size = 0;             // size of one element
};

struct Gr2Type {
    static constexpr std::size_t max_members = 256;

    std::vector<Gr2Member> members;
    std::uint32_t size = 0;

    static Gr2Type read(const Gr2File& file, Gr2File::Location location);
    const Gr2Member* find(std::string_view name) const;
};

struct Gr2Transform {
    std::uint32_t flags = 0; // 1: has a position, 2: an orientation, 4: scale and shear
    std::array<float, 3> position{};
    std::array<float, 4> orientation{0, 0, 0, 1}; // a quaternion, x y z w
    std::array<float, 9> scale_shear{1, 0, 0, 0, 1, 0, 0, 0, 1};

    static constexpr std::size_t serialized_size = 68;

    bool operator==(const Gr2Transform&) const = default;
};

class Gr2Array;

// One structure in a file, read by the names of its members. Asking for a member that the structure lacks,
// or for a value of another kind than the member's, is an error.
class Gr2Object {
public:
    Gr2Object(const Gr2File& file, Gr2File::Location type, Gr2File::Location location);
    Gr2Object(const Gr2File& file, std::shared_ptr<const Gr2Type> type, Gr2File::Location location);
    static Gr2Object root(const Gr2File& file);

    const Gr2File& file() const { return *file_; }
    const Gr2Type& type() const { return *type_; }
    Gr2File::Location location() const { return location_; }

    bool has(std::string_view member) const { return type_->find(member) != nullptr; }
    const Gr2Member& member(std::string_view name) const;

    std::int64_t integer(std::string_view member, std::size_t index = 0) const;
    // Any numeric member. Normal and binormal integers are converted to the fraction that they represent.
    float real(std::string_view member, std::size_t index = 0) const;
    std::string text(std::string_view member) const;
    Gr2Transform transform(std::string_view member) const;
    Gr2Object part(std::string_view member, std::size_t index = 0) const;
    std::optional<Gr2Object> target(std::string_view member) const;
    Gr2Array array(std::string_view member) const;

private:
    const Gr2File* file_;
    std::shared_ptr<const Gr2Type> type_;
    Gr2File::Location location_;
};

// The elements a member points to, in whichever of the three array kinds the file holds them.
class Gr2Array {
public:
    Gr2Array(const Gr2File& file, std::shared_ptr<const Gr2Type> type, std::optional<Gr2File::Location> location,
             std::size_t size, bool of_references);

    const Gr2File& file() const { return *file_; }
    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    const Gr2Type& type() const { return *type_; }
    // Contiguous elements start at location(), with a stride of type().size.
    bool contiguous() const { return !of_references_; }
    std::optional<Gr2File::Location> location() const { return location_; }

    Gr2Object operator[](std::size_t index) const;

private:
    const Gr2File* file_;
    std::shared_ptr<const Gr2Type> type_;
    std::optional<Gr2File::Location> location_;
    std::size_t size_;
    bool of_references_;
};

} // namespace odl::formats
