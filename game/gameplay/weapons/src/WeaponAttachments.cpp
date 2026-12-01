#include "gameplay/weapons/WeaponAttachments.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace gameplay::weapons {

namespace {
AttachmentSlot ParseSlot(const std::string& s) {
    if (s == "barrel") return AttachmentSlot::Barrel;
    if (s == "magazine") return AttachmentSlot::Magazine;
    if (s == "grip") return AttachmentSlot::Grip;
    if (s == "laser") return AttachmentSlot::Laser;
    if (s == "ammo") return AttachmentSlot::Ammo;
    return AttachmentSlot::Optic;
}
} // namespace

bool AttachmentDatabase::LoadFromVfs(const std::string& path) {
    std::string text;
    if (!engine::core::Vfs::ReadText(path, text)) {
        ENGINE_WARN("AttachmentDatabase: failed to read '{}'", path);
        return false;
    }

    try {
        const auto root = nlohmann::json::parse(text);
        if (!root.contains("attachments") || !root["attachments"].is_array()) {
            return false;
        }
        m_attachments.clear();
        for (const auto& a : root["attachments"]) {
            AttachmentDefinition def;
            def.id = a.at("id").get<std::string>();
            def.displayName = a.value("displayName", def.id);
            def.modelPath = a.value("modelPath", std::string(""));
            def.slot = ParseSlot(a.value("slot", std::string("optic")));
            def.buyCost = a.value("buyCost", 0u);
            def.silenced = a.value("silenced", false);
            def.adsFovMultiplier = a.value("adsFovMultiplier", 1.0f);
            def.adsSpreadMultiplier = a.value("adsSpreadMultiplier", 1.0f);
            def.hipfireSpreadMultiplier = a.value("hipfireSpreadMultiplier", 1.0f);
            def.recoilMultiplier = a.value("recoilMultiplier", 1.0f);
            def.rangeMultiplier = a.value("rangeMultiplier", 1.0f);
            def.damageMultiplier = a.value("damageMultiplier", 1.0f);
            def.armorPenetration = a.value("armorPenetration", 0.0f);
            def.magSizeBonus = a.value("magSizeBonus", 0);
            def.ammoKind = static_cast<uint8_t>(a.value("ammoKind", 0));
            m_attachments.push_back(std::move(def));
        }
        ENGINE_INFO("Loaded {} weapon attachments from '{}'", m_attachments.size(), path);
        return !m_attachments.empty();
    } catch (const std::exception& e) {
        ENGINE_ERROR("AttachmentDatabase parse error: {}", e.what());
        return false;
    }
}

const AttachmentDefinition* AttachmentDatabase::Find(const std::string& id) const {
    for (const auto& a : m_attachments) {
        if (a.id == id) return &a;
    }
    return nullptr;
}

std::vector<const AttachmentDefinition*> AttachmentDatabase::BySlot(AttachmentSlot slot) const {
    std::vector<const AttachmentDefinition*> out;
    for (const auto& a : m_attachments) {
        if (a.slot == slot) out.push_back(&a);
    }
    return out;
}

WeaponDefinition AttachmentDatabase::ApplyToWeapon(
    const WeaponDefinition& base,
    const EquippedAttachments& equipped) const {
    WeaponDefinition out = base;
    const std::string ids[6] = {
        equipped.opticId, equipped.barrelId, equipped.magazineId,
        equipped.gripId, equipped.laserId, equipped.ammoId
    };
    for (const auto& id : ids) {
        if (const auto* att = Find(id)) {
            out.adsFovDeg = std::clamp(out.adsFovDeg * att->adsFovMultiplier, 12.0f, 80.0f);
            out.adsSpreadDeg = std::max(0.01f, out.adsSpreadDeg * att->adsSpreadMultiplier);
            out.baseSpreadDeg = std::max(0.02f, out.baseSpreadDeg * att->hipfireSpreadMultiplier);
            out.recoilPitchDeg = std::max(0.05f, out.recoilPitchDeg * att->recoilMultiplier);
            out.recoilYawMaxDeg = std::max(0.02f, out.recoilYawMaxDeg * att->recoilMultiplier);
            out.damageFalloffStartMeters *= att->rangeMultiplier;
            out.damageFalloffEndMeters *= att->rangeMultiplier;
            out.baseDamage = std::max(1.0f, out.baseDamage * att->damageMultiplier);
            out.armorPenetration = std::clamp(out.armorPenetration + att->armorPenetration, 0.0f, 0.85f);
            if (att->ammoKind != 0) {
                out.ammoKind = att->ammoKind;
            }
            out.silenced = out.silenced || att->silenced;
            if (att->slot == AttachmentSlot::Optic) {
                if (att->adsFovMultiplier <= 0.45f) out.scopeMaxZoomX = std::max(out.scopeMaxZoomX, 12.0f);
                else if (att->adsFovMultiplier <= 0.65f) out.scopeMaxZoomX = std::max(out.scopeMaxZoomX, 4.0f);
                else if (att->adsFovMultiplier <= 0.90f) out.scopeMaxZoomX = std::max(out.scopeMaxZoomX, 2.0f);
            }
            const int32_t newMag = static_cast<int32_t>(out.magazineSize) + att->magSizeBonus;
            const int32_t magDelta = newMag - static_cast<int32_t>(out.magazineSize);
            out.magazineSize = static_cast<uint32_t>(std::max<int32_t>(1, newMag));
            // Extended/drum magazines also bring extra reserve ammunition.
            if (magDelta > 0) {
                out.reserveAmmoMax += static_cast<uint32_t>(magDelta * 3);
            }
        }
    }
    return out;
}

} // namespace gameplay::weapons
