#pragma once

#include "engine/input/InputActions.hpp"
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace engine::networking {

static constexpr uint32_t kNetProtocolMagic = 0x46505334u; // 'FPS4'
static constexpr uint16_t kNetProtocolVersion = 10;

enum class PacketType : uint8_t {
    ClientHello = 1,
    ServerWelcome = 2,
    ClientInput = 3,
    WorldSnapshot = 4,
    ClientCommand = 5,
    ChatMessage = 6,
    VoiceFrame = 7
};

enum class ChatChannel : uint8_t {
    All = 0,
    Team = 1,
    System = 2
};

struct ChatMessagePacket {
    uint32_t senderActorId = 0;
    uint8_t senderTeamId = 0;
    ChatChannel channel = ChatChannel::Team;
    std::string senderName;
    std::string text;
};

enum class VoiceScope : uint8_t {
    Squad = 0,
    Proximity = 1
};

struct VoiceFramePacket {
    uint32_t speakerActorId = 0;
    uint8_t speakerTeamId = 0;
    VoiceScope scope = VoiceScope::Squad;
    uint32_t sequence = 0;
    glm::vec3 worldPos{0.0f};
    std::vector<uint8_t> encodedAudio;
};

enum class ClientCommandType : uint8_t {
    BuyWeapon = 0,
    BuyArmor = 1,
    BuyThrowable = 2,
    BuyAttachment = 3,
    BuyArmorPlate = 4,
    BuyC4 = 5,
    BuyBallisticShield = 6,
    SetWeapon = 7,
    SetAttachments = 8,
    SetOperator = 9,
    BuyGadget = 10,
    SetPerks = 11
};

struct ClientHelloPacket {
    uint16_t protocolVersion = kNetProtocolVersion;
    std::string playerName;
    std::string authToken;
    std::string weaponId;
    std::string operatorId = "vanguard";
    uint32_t skinIndex = 0;
    std::string opticId = "optic_iron";
    std::string barrelId = "barrel_none";
    std::string magazineId = "mag_standard";
    std::string gripId = "grip_none";
    std::string laserId = "laser_none";
    std::string ammoId = "ammo_fmj";
    uint8_t perkMask = 0;
};

struct ServerWelcomePacket {
    uint16_t protocolVersion = kNetProtocolVersion;
    uint32_t assignedActorId = 0;
    uint8_t assignedTeamId = 0;
    uint32_t tickRateHz = 60;
    std::string mapConfigPath;
    std::string modeId;
    std::string modeDisplayName;
    bool teamBased = true;
    bool allowPerspectiveSwitch = true;
    uint32_t scoreLimit = 25;
    uint32_t mutatorFlags = 0;
    float mutatorGravityScale = 1.0f;
    float mutatorSpeedScale = 1.0f;
    float mutatorDamageScale = 1.0f;
};

struct ClientInputPacket {
    uint32_t clientTick = 0;
    uint32_t lastReceivedServerTick = 0;
    uint32_t clientRttMs = 0;
    engine::input::PlayerInputCmd cmd{};
};

struct ClientCommandPacket {
    ClientCommandType type = ClientCommandType::BuyWeapon;
    uint8_t u8Arg = 0;
    uint32_t u32Arg = 0;
    std::string strArg;
    std::array<std::string, 6> attachmentIds{
        "optic_iron", "barrel_none", "mag_standard", "grip_none", "laser_none", "ammo_fmj"
    };
};

// Delta compression bitmask flags for NetActorState
namespace ActorDeltaMask {
static constexpr uint16_t PosVel        = 1u << 0;
static constexpr uint16_t Aim           = 1u << 1;
static constexpr uint16_t Vitals        = 1u << 2;
static constexpr uint16_t Ammo          = 1u << 3;
static constexpr uint16_t Score         = 1u << 4;
static constexpr uint16_t StatusFlags   = 1u << 5;
static constexpr uint16_t NameTeam      = 1u << 6;
static constexpr uint16_t LoadoutAndTac = 1u << 7;
static constexpr uint16_t All           = 0xFFu;
} // namespace ActorDeltaMask

struct NetActorState {
    uint32_t actorId = 0;
    uint8_t teamId = 0;
    bool isBot = false;
    bool alive = true;
    bool isCrouching = false;
    bool isSprinting = false;
    bool isReloading = false;
    bool isFiring = false;
    bool hasBallisticShield = false;
    bool isProne = false;
    bool isDowned = false;
    bool isWallRunning = false;
    bool isMantling = false;
    bool isCookingGrenade = false;
    bool isAds = false;
    bool buyAllowed = false;
    bool isCloaked = false;
    bool isCorroded = false;
    bool isInfected = false;
    bool isVip = false;
    uint8_t waveArchetype = 0;
    int8_t livesRemaining = -1;
    uint8_t activeFireMode = 0;
    bool isBipodBraced = false;
    bool sensorRevealed = false;
    uint8_t weaponCategory = 0;
    uint8_t skinIndex = 0;
    float leanAlpha = 0.0f;
    float grenadeCookRatio = 0.0f;
    float suppression = 0.0f;
    float reviveProgress = 0.0f;
    float bleedOutRemainingSec = 0.0f;
    std::string displayName;

    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    float yawDeg = -90.0f;
    float pitchDeg = 0.0f;
    float health = 100.0f;
    float maxHealth = 65.0f;
    float armor = 50.0f;
    float maxArmor = 25.0f;
    uint8_t armorTier = 1;
    float flashBlindTimer = 0.0f;
    float recentDamageTimer = 0.0f;
    glm::vec3 lastAttackerPos{0.0f};

    uint32_t ammoInMag = 30;
    uint32_t reserveAmmo = 150;
    uint32_t magazineSize = 30;
    float reloadProgress = 0.0f;

    uint32_t kills = 0;
    uint32_t deaths = 0;
    uint32_t score = 0;

    uint8_t activeSlot = 0;
    std::string weaponId = "ar_m4";
    int32_t credits = 1200;
    uint8_t selectedThrowable = 0;
    std::array<uint8_t, 6> throwableCounts{2, 1, 1, 0, 1, 0};
    uint8_t spareArmorPlates = 1;
    uint8_t c4Charges = 0;
    uint8_t heldGadget = 0;
    uint8_t gadgetCharges = 0;
    uint8_t scorestreakAvailMask = 0;
    float uavRemainingSec = 0.0f;
    float abilityCooldown = 0.0f;
    uint8_t operatorAbility = 0;
    float abilityActiveTimer = 0.0f;
    float flowMomentum = 0.0f;
    float stimOverdriveTimer = 0.0f;
    float empDisruptedTimer = 0.0f;
    uint32_t killstreak = 0;
    float respawnTimer = 0.0f;
    uint8_t perkMask = 0;
    float tacticalBattery = 1.0f;
};

struct NetKillFeedEvent {
    std::string killerName;
    std::string victimName;
    std::string weaponName;
    bool headshot = false;
};

struct NetVfxEvent {
    uint8_t type = 0; // Matches GameplayVfxType
    uint8_t weaponCategory = 0;
    bool headshot = false;
    bool silenced = false;
    bool armorHit = false;
    uint8_t surfaceType = 0;
    uint8_t ammoKind = 0;
    uint32_t actorId = 0;
    glm::vec3 start{0.0f};
    glm::vec3 end{0.0f};
    glm::vec3 incomingDir{0.0f, 0.0f, -1.0f};
    float radius = 1.0f;
};

struct NetAudioEvent {
    uint8_t type = 0; // Matches GameplayAudioEventType
    uint8_t weaponCategory = 0;
    uint8_t surfaceType = 0;
    bool silenced = false;
    uint32_t actorId = 0;
    glm::vec3 position{0.0f};
};

struct NetDomZone {
    std::string id;
    std::string name;
    glm::vec3 position{0.0f};
    float radius = 4.0f;
    int32_t ownerTeam = -1;
    float captureProgress = 0.0f;
};

struct NetFlagState {
    uint8_t teamId = 0;
    glm::vec3 homePosition{0.0f};
    glm::vec3 worldPosition{0.0f};
    uint32_t carrierActorId = 0;
    bool atHome = true;
};

struct NetSndBomb {
    bool planted = false;
    int32_t siteIndex = -1;
    glm::vec3 position{0.0f};
    float fuseRemainingSec = 35.0f;
    float plantProgress = 0.0f;
    float defuseProgress = 0.0f;
};

struct NetTacticalPing {
    bool active = false;
    bool isEnemySpot = false;
    glm::vec3 position{0.0f};
    float remainingSec = 0.0f;
    std::string label;
};

struct NetWorldPickup {
    uint32_t id = 0;
    uint8_t kind = 0;
    glm::vec3 position{0.0f};
    bool available = true;
    bool oneShotDrop = false;
    std::string weaponId;
    std::string displayName;
    uint32_t ammoInMag = 0;
    uint32_t reserveAmmo = 0;
};

struct NetDestructible {
    uint32_t id = 0;
    uint8_t kind = 0;
    glm::vec3 position{0.0f};
    glm::vec3 halfExtents{0.38f, 0.55f, 0.38f};
    bool destroyed = false;
    bool doorOpen = false;
};

struct NetDeployableGadget {
    uint32_t id = 0;
    uint32_t ownerActorId = 0;
    uint8_t ownerTeam = 0;
    uint8_t kind = 1;
    glm::vec3 position{0.0f};
    float yawDeg = 0.0f;
    float hp = 160.0f;
    float maxHp = 160.0f;
    float remainingSec = 35.0f;
    float empDisabledSec = 0.0f;
    bool firing = false;
};

struct NetProjectile {
    uint8_t throwableKind = 0;
    bool isStickyC4 = false;
    bool stuck = false;
    bool isCrossbowBolt = false;
    bool isRocket = false;
    glm::vec3 position{0.0f};
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
};

struct NetBullet {
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    uint8_t category = 0;
    float rollRad = 0.0f;
};

struct NetDamagePopup {
    glm::vec3 worldPos{0.0f};
    float damage = 0.0f;
    bool headshot = false;
    bool armorBroken = false;
    bool killed = false;
};

struct NetLocalFeedback {
    bool hasHitNotice = false;
    float hitDamage = 0.0f;
    float hitDistance = 0.0f;
    bool hitHeadshot = false;
    bool hitArmorBroken = false;
    bool hitKilled = false;

    bool hasPickupNotice = false;
    uint8_t pickupNoticeKind = 0;
    std::string pickupNoticeText;

    float recoilPitchDeg = 0.0f;
    float recoilYawDeg = 0.0f;
    bool shotShake = false;
    bool killImpact = false;
    float landingImpact = 0.0f;

    std::vector<NetDamagePopup> newPopups;
};

struct WorldSnapshotPacket {
    uint32_t serverTick = 0;
    uint32_t baselineTick = 0; // 0 = full keyframe snapshot
    uint32_t lastAckedInputSeq = 0;
    float remainingTimeSec = 300.0f;
    uint32_t teamScores[2]{0, 0};
    uint8_t matchPhase = 0;
    int32_t winningTeam = -1;
    uint32_t winnerActorId = 0;

    int32_t hardpointZoneIndex = -1;
    float hardpointRotateRemainingSec = 0.0f;
    bool hardpointContested = false;
    uint32_t currentWave = 1;
    float buyPhaseRemainingSec = 0.0f;
    float roundFreezeRemainingSec = 0.0f;
    float extractionProgress = 0.0f;
    float blackoutRemainingSec = 0.0f;
    float weatherSquallRemainingSec = 0.0f;
    uint8_t weatherSquallKind = 0;
    bool powerSwitchReady = false;
    bool bountyActive = false;
    uint32_t bountyTargetActorId = 0;
    float bountyRemainingSec = 0.0f;
    uint32_t bountyRewardCredits = 450;
    std::string bannerText;
    float bannerTimer = 0.0f;
    bool reconDroneActive = false;
    glm::vec3 reconDronePos{0.0f};
    float reconDroneYawDeg = 0.0f;
    uint8_t reconDroneTeam = 0;

    std::vector<std::pair<uint16_t, NetActorState>> actorDeltas;
    std::vector<NetKillFeedEvent> recentKills;
    std::vector<NetVfxEvent> recentVfx;
    std::vector<NetAudioEvent> recentAudio;

    std::vector<NetDomZone> domZones;
    NetFlagState flags[2]{};
    NetSndBomb sndBomb{};
    NetTacticalPing tacticalPing{};
    std::vector<NetWorldPickup> pickups;
    std::vector<NetDestructible> destructibles;
    std::vector<NetDeployableGadget> deployableGadgets;
    std::vector<NetProjectile> projectiles;
    std::vector<NetBullet> bullets;
    NetLocalFeedback localFeedback{};
};

class NetProtocol {
public:
    static std::vector<uint8_t> EncodeClientHello(const ClientHelloPacket& pkt);
    static bool DecodeClientHello(const uint8_t* data, size_t size, ClientHelloPacket& out);

    static std::vector<uint8_t> EncodeServerWelcome(const ServerWelcomePacket& pkt);
    static bool DecodeServerWelcome(const uint8_t* data, size_t size, ServerWelcomePacket& out);

    static std::vector<uint8_t> EncodeClientInput(const ClientInputPacket& pkt);
    static bool DecodeClientInput(const uint8_t* data, size_t size, ClientInputPacket& out);

    static std::vector<uint8_t> EncodeClientCommand(const ClientCommandPacket& pkt);
    static bool DecodeClientCommand(const uint8_t* data, size_t size, ClientCommandPacket& out);

    static std::vector<uint8_t> EncodeChatMessage(const ChatMessagePacket& pkt);
    static bool DecodeChatMessage(const uint8_t* data, size_t size, ChatMessagePacket& out);

    static std::vector<uint8_t> EncodeVoiceFrame(const VoiceFramePacket& pkt);
    static bool DecodeVoiceFrame(const uint8_t* data, size_t size, VoiceFramePacket& out);

    /// Encodes a delta-compressed snapshot relative to optional baselineActors.
    static std::vector<uint8_t> EncodeWorldSnapshot(
        const WorldSnapshotPacket& fullOrDelta,
        const std::vector<NetActorState>* baselineActors = nullptr);

    /// Decodes snapshot and applies deltas on top of currentState to produce updated full state.
    static bool DecodeWorldSnapshot(
        const uint8_t* data,
        size_t size,
        WorldSnapshotPacket& outPkt,
        std::vector<NetActorState>* inOutAccumulatedActors = nullptr);

    static bool PeekPacketType(const uint8_t* data, size_t size, PacketType& outType);
};

} // namespace engine::networking
