#pragma once

// Stable identifiers for persisted objects (assets, tracks, clips, markers...).
// Random UUID v4 values, serialized as canonical lowercase 8-4-4-4-12 text.
// Id<Tag> prevents mixing identifiers of different object kinds.

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace studio::core {

class Uuid {
public:
    constexpr Uuid() noexcept = default;  // nil UUID

    [[nodiscard]] static Uuid generate();
    // Accepts canonical 36-character form, either letter case. Nothing else.
    [[nodiscard]] static std::optional<Uuid> parse(std::string_view text);

    [[nodiscard]] std::string toString() const;
    [[nodiscard]] constexpr bool isNil() const noexcept {
        for (auto b : bytes_) {
            if (b != 0) return false;
        }
        return true;
    }
    [[nodiscard]] constexpr const std::array<std::uint8_t, 16>& bytes() const noexcept { return bytes_; }

    friend constexpr auto operator<=>(const Uuid&, const Uuid&) noexcept = default;

private:
    std::array<std::uint8_t, 16> bytes_{};
};

template <class Tag>
class Id {
public:
    constexpr Id() noexcept = default;  // nil
    constexpr explicit Id(Uuid uuid) noexcept : uuid_(uuid) {}

    [[nodiscard]] static Id generate() { return Id(Uuid::generate()); }
    [[nodiscard]] static std::optional<Id> parse(std::string_view text) {
        if (auto u = Uuid::parse(text)) return Id(*u);
        return std::nullopt;
    }

    [[nodiscard]] constexpr const Uuid& uuid() const noexcept { return uuid_; }
    [[nodiscard]] constexpr bool isNil() const noexcept { return uuid_.isNil(); }
    [[nodiscard]] std::string toString() const { return uuid_.toString(); }

    friend constexpr auto operator<=>(const Id&, const Id&) noexcept = default;

private:
    Uuid uuid_;
};

}  // namespace studio::core

template <>
struct std::hash<studio::core::Uuid> {
    std::size_t operator()(const studio::core::Uuid& u) const noexcept {
        // UUID v4 bytes are random, so folding them is a good hash.
        std::uint64_t h = 0;
        for (auto b : u.bytes()) h = (h * 131) ^ b;
        return static_cast<std::size_t>(h);
    }
};

template <class Tag>
struct std::hash<studio::core::Id<Tag>> {
    std::size_t operator()(const studio::core::Id<Tag>& id) const noexcept {
        return std::hash<studio::core::Uuid>{}(id.uuid());
    }
};
