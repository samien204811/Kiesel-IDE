#pragma once

#include <string_view>

namespace kiesel::quartz {
    enum class TypeKind { Invalid, Int };

    class Type {
    public:
        constexpr Type() noexcept = default;

        constexpr explicit Type(TypeKind kind) noexcept
            : kind(kind) {
        }

        [[nodiscard]]
        constexpr TypeKind getKind() const noexcept {
            return kind;
        }

        [[nodiscard]]
        constexpr bool isValid() const noexcept {
            return kind != TypeKind::Invalid;
        }

        [[nodiscard]]
        constexpr bool isInteger() const noexcept {
            return kind == TypeKind::Int;
        }

        [[nodiscard]]
        static constexpr Type getInt() noexcept {
            return Type(TypeKind::Int);
        }

        [[nodiscard]]
        static constexpr Type invalid() noexcept {
            return Type(TypeKind::Invalid);
        }

        [[nodiscard]]
        static constexpr Type fromName(std::string_view name) noexcept {
            if (name == "int")
                return getInt();

            return invalid();
        }

        [[nodiscard]]
        constexpr std::string_view getName() const noexcept {
            switch (kind) {
                case TypeKind::Int:
                    return "int";

                case TypeKind::Invalid:
                default:
                    return "<invalid>";
            }
        }

        [[nodiscard]]
        constexpr bool operator==(const Type &other) const noexcept {
            return kind == other.kind;
        }

        [[nodiscard]]
        constexpr bool operator!=(const Type &other) const noexcept {
            return !(*this == other);
        }

    private:
        TypeKind kind = TypeKind::Invalid;
    };
} // namespace kiesel::quartz
