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
    struct Place {
        std::uint32_t section = 0;
        std::uint32_t offset = 0;

        auto operator<=>(const Place&) const = default;
        Place operator+(std::size_t bytes) const { return {section, offset + static_cast<std::uint32_t>(bytes)}; }
    };

    enum class Packing : std::uint32_t { None = 0, Oodle0 = 1, Oodle1 = 2 };

    struct Section {
        Packing packing = Packing::None;
        std::uint32_t alignment = 0;
        std::vector<std::byte> data; // unpacked
    };

    static constexpr std::size_t max_sections = 32;
    static constexpr std::size_t max_unpacked_size = std::size_t{256} << 20;

    static Gr2File parse(std::span<const std::byte> file);
    // What the file's header holds as its checksum, and what the file's bytes add up to.
    static std::uint32_t stored_checksum(std::span<const std::byte> file);
    static std::uint32_t checksum(std::span<const std::byte> file);

    std::uint32_t tag = 0; // the revision of Granny's structures that the data follows
    Place root_type;
    Place root;
    std::vector<Section> sections;

    std::span<const std::byte> bytes(Place place, std::size_t size) const;
    // Where the pointer held at `place` leads; nothing when it is null.
    std::optional<Place> pointer(Place place) const;
    std::string text(Place place) const;

private:
    struct Pointer {
        std::uint32_t from = 0;
        Place to;
    };

    std::vector<std::vector<Pointer>> pointers_; // of each section, in the order of `from`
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
    std::optional<Gr2File::Place> type; // of what the member holds or leads to
    std::uint32_t count = 1;            // elements held in the object itself
    std::uint32_t offset = 0;           // of the first element, from the object's start
    std::uint32_t size = 0;             // of one element
};

struct Gr2Type {
    static constexpr std::size_t max_members = 256;

    std::vector<Gr2Member> members;
    std::uint32_t size = 0;

    static Gr2Type read(const Gr2File& file, Gr2File::Place place);
    const Gr2Member* find(std::string_view name) const;
};

struct Gr2Transform {
    std::uint32_t flags = 0; // 1: has a position, 2: an orientation, 4: scale and shear
    std::array<float, 3> position{};
    std::array<float, 4> orientation{0, 0, 0, 1}; // a quaternion, x y z w
    std::array<float, 9> scale_shear{1, 0, 0, 0, 1, 0, 0, 0, 1};

    static constexpr std::size_t packed_size = 68;

    bool operator==(const Gr2Transform&) const = default;
};

class Gr2Array;

// One structure in a file, read by the names of its members. Asking for a member that the structure lacks,
// or for a value of another kind than the member's, is an error.
class Gr2Object {
public:
    Gr2Object(const Gr2File& file, Gr2File::Place type, Gr2File::Place place);
    Gr2Object(const Gr2File& file, std::shared_ptr<const Gr2Type> type, Gr2File::Place place);
    static Gr2Object root(const Gr2File& file);

    const Gr2File& file() const { return *file_; }
    const Gr2Type& type() const { return *type_; }
    Gr2File::Place place() const { return place_; }

    bool has(std::string_view member) const { return type_->find(member) != nullptr; }
    const Gr2Member& member(std::string_view name) const;

    std::int64_t integer(std::string_view member, std::size_t index = 0) const;
    // Any number; a normal or binormal integer comes out as the fraction it stands for.
    float real(std::string_view member, std::size_t index = 0) const;
    std::string text(std::string_view member) const;
    Gr2Transform transform(std::string_view member) const;
    Gr2Object part(std::string_view member, std::size_t index = 0) const;
    std::optional<Gr2Object> target(std::string_view member) const;
    Gr2Array array(std::string_view member) const;

private:
    const Gr2File* file_;
    std::shared_ptr<const Gr2Type> type_;
    Gr2File::Place place_;
};

// The elements a member leads to, whichever of its three ways the file holds them in.
class Gr2Array {
public:
    Gr2Array(const Gr2File& file, std::shared_ptr<const Gr2Type> type, std::optional<Gr2File::Place> place,
             std::size_t size, bool of_references);

    const Gr2File& file() const { return *file_; }
    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    const Gr2Type& type() const { return *type_; }
    // Elements that lie one after another start here, type().size apart.
    bool contiguous() const { return !of_references_; }
    std::optional<Gr2File::Place> place() const { return place_; }

    Gr2Object operator[](std::size_t index) const;

private:
    const Gr2File* file_;
    std::shared_ptr<const Gr2Type> type_;
    std::optional<Gr2File::Place> place_;
    std::size_t size_;
    bool of_references_;
};

} // namespace odl::formats
