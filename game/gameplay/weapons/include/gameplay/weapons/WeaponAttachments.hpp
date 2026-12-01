#pragma once

#include "gameplay/weapons/WeaponConfig.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace gameplay::weapons {

enum class AttachmentSlot : uint8_t {
    Optic = 0,
    Barrel = 1,
    Magazine = 2,
    Grip = 3,
    Laser = 4,
    Ammo = 5
};

struct AttachmentDefinition {
    std::string id;
    std::string displayName;
    std::string modelPath;
    AttachmentSlot slot = AttachmentSlot::Optic;
    uint32_t buyCost = 0;
    bool silenced = false;
    float adsFovMultiplier = 1.0f;
    float adsSpreadMultiplier = 1.0f;
    float hipfireSpreadMultiplier = 1.0f;
    float recoilMultiplier = 1.0f;
    float rangeMultiplier = 1.0f;
    float damageMultiplier = 1.0f;
    float armorPenetration = 0.0f;
    int32_t magSizeBonus = 0;
    uint8_t ammoKind = 0; // 0=FMJ, 1=ArmorPiercing, 2=Incendiary, 3=Subsonic
};

struct EquippedAttachments {
    std::string opticId = "optic_iron";
    std::string barrelId = "barrel_none";
    std::string magazineId = "mag_standard";
    std::string gripId = "grip_none";
    std::string laserId = "laser_none";
    std::string ammoId = "ammo_fmj";
};

class AttachmentDatabase {
public:
    bool LoadFromVfs(const std::string& path = "config/attachments.json");
    [[nodiscard]] const AttachmentDefinition* Find(const std::string& id) const;
    [[nodiscard]] std::vector<const AttachmentDefinition*> BySlot(AttachmentSlot slot) const;

    [[nodiscard]] WeaponDefinition ApplyToWeapon(
        const WeaponDefinition& base,
        const EquippedAttachments& equipped) const;

private:
    std::vector<AttachmentDefinition> m_attachments;
};

} // namespace gameplay::weapons
