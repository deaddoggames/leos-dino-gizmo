#pragma once

#include <Arduino.h>

enum class SoundId : uint8_t {
    BOOT_CHIME = 0,
    UI_BEEP,
    RADAR_PING,
    SHRINK_BEAM,
    GROW_BEAM,
    GIZMO_ACTIVATE,
    DINO_TREX,
    DINO_TRICERATOPS,
    DINO_DIPLODOCUS,
    DINO_STEGOSAURUS,
    DINO_RAPTOR,
    DINO_PTERANODON,
    DINO_ANKYLOSAURUS,
    DINO_SPINOSAURUS
};

struct DinoEntry {
    const char *id;
    const char *name;
    const char *nickname;
    const char *era;
    const char *diet;
    const char *sizeText;
    const char *fact;
    uint32_t accentHex;
    uint32_t badgeBgHex;
    SoundId roarSound;
};

static const DinoEntry kDinosaurs[] = {
    {
        "trex",
        "Tyrannosaurus Rex",
        "Tyrant Lizard King",
        "Late Cretaceous (68 MYA)",
        "Carnivore",
        "12m long | 4m tall",
        "Its jaw bite was strong enough to crush solid bone, and its teeth were as big as bananas!",
        0xFF5252,
        0x2E1115,
        SoundId::DINO_TREX
    },
    {
        "triceratops",
        "Triceratops",
        "Three-Horned Face",
        "Late Cretaceous (68 MYA)",
        "Herbivore",
        "9m long | 3m tall",
        "It had three sharp horns and a huge bony frill to protect its neck from hungry predators!",
        0xFFB300,
        0x2B2009,
        SoundId::DINO_TRICERATOPS
    },
    {
        "diplodocus",
        "Diplodocus",
        "Double Beam Giant",
        "Late Jurassic (154 MYA)",
        "Herbivore",
        "26m long | 5m tall",
        "Its whip-like tail could crack faster than the speed of sound to scare off attackers!",
        0x2EE56B,
        0x0C2A1A,
        SoundId::DINO_DIPLODOCUS
    },
    {
        "stegosaurus",
        "Stegosaurus",
        "Roofed Lizard",
        "Late Jurassic (150 MYA)",
        "Herbivore",
        "9m long | 4m tall",
        "It had 17 bony plates along its back and four spiky tail thagomizers for defence!",
        0x40C4FF,
        0x0D2433,
        SoundId::DINO_STEGOSAURUS
    },
    {
        "raptor",
        "Velociraptor",
        "Swift Thief",
        "Late Cretaceous (75 MYA)",
        "Carnivore",
        "2m long | Feathered",
        "No bigger than a large turkey, it hunted swiftly with a curved sickle claw on each foot!",
        0xFF8A65,
        0x2E1912,
        SoundId::DINO_RAPTOR
    },
    {
        "pteranodon",
        "Pteranodon",
        "Winged & Toothless",
        "Late Cretaceous (86 MYA)",
        "Piscivore (Fish)",
        "7m wingspan",
        "Not a dinosaur, but a flying reptile! It soared over prehistoric seas scooping up fish.",
        0xB388FF,
        0x201536,
        SoundId::DINO_PTERANODON
    },
    {
        "ankylosaurus",
        "Ankylosaurus",
        "Armoured Tank",
        "Late Cretaceous (68 MYA)",
        "Herbivore",
        "8m long | Armoured",
        "Even its eyelids had armour plates! Its heavy bone club tail could shatter a T-Rex ankle.",
        0xFFD54F,
        0x2A230D,
        SoundId::DINO_ANKYLOSAURUS
    },
    {
        "spinosaurus",
        "Spinosaurus",
        "Spine Lizard",
        "Mid Cretaceous (99 MYA)",
        "Carnivore / Fish",
        "15m long | Sail-back",
        "With a 2-metre sail and paddle tail, it swam through ancient rivers hunting giant fish!",
        0x00E5FF,
        0x08262E,
        SoundId::DINO_SPINOSAURUS
    }
};

static constexpr size_t kDinoCount = sizeof(kDinosaurs) / sizeof(kDinosaurs[0]);
