/* ============================================================================
   MurimSim — Character Creator & NPC Forge Curated Data & Palettes
   ============================================================================ */

(function (global) {
  "use strict";

  const KAWAII_PHYSICS_TOKENS = [
    "L_StraightBangs", "L_MessyClumps", "L_Straight",
    "M_BobCurly", "M_BobMessy", "M_Layered", "M_SideSweptFringe",
    "S_LowPonytail", "M_BobStraight", "M_BobBangs", "M_BobSlick",
    "M_TwistedBraids", "S_Updo", "S_UpdoBuns", "HighPonytail_01",
    "Beard_EPIC_L_Messy", "Beard_EPIC_Goatee_L_Scraggly",
    "Beard_EPIC_L_Full", "Beard_EPIC_M_Pointed", "Beard_EPIC_M_Curly"
  ];

  global.MurimCreatorData = {
    MAIN_TABS: [
      { id: "body",   label: "Body",   state: "Body",         sub: "Build, Muscle & Height" },
      { id: "face",   label: "Face",   state: "Face Shape",   sub: "Heritage, Sculpt & Pose" },
      { id: "hair",   label: "Hair",   state: "Hair & Beard", sub: "Hairstyles, Facial Hair & Color" },
      { id: "skin",   label: "Skin",   state: "Skin & Eyes",  sub: "Tone, Aging, Markings & Eyes" },
      { id: "outfit", label: "Outfit", state: "Outfit",       sub: "Garments & Dye Palette" }
    ],

    OUTFIT_SLOTS: [
      { param: "Outfit_Head",  label: "Headgear" },
      { param: "Outfit_Torso", label: "Robe" },
      { param: "Outfit_Hands", label: "Gloves" },
      { param: "Outfit_Legs",  label: "Trousers" },
      { param: "Outfit_Feet",  label: "Boots" }
    ],

    GROOM_SLOTS: [
      { param: "HairStyle",     label: "Hairstyle" },
      { param: "EyebrowsStyle", label: "Eyebrows" },
      { param: "BeardStyle",    label: "Beard" },
      { param: "MustacheStyle", label: "Mustache" }
    ],

    FRIENDLY_NAMES: {
      "Melanin": "Melanin",
      "AgeWeight": "Age",
      "AgeNormalStrength": "Wrinkle Depth",
      "FaceSkinIndex": "Complexion",
      "FaceSkinMix": "Complexion Blend",
      "SkinRoughness": "Skin Matte",
      "ScarIntensity": "Scars",
      "StubbleIntensity": "Stubble",
      "IrisRadiusUV": "Iris Size",
      "PupilScale": "Pupil Size",
      "LimbalRing": "Limbal Ring",
      "ScleraWear": "Eye Wear",
      "ScleraVeins": "Eye Veins",
      "IrisStyle": "Iris Pattern",
      "BodyTattooStyle": "Body Tattoo",
      "BodyTattooOpacity": "Ink Opacity",
      "FaceTattooStyle": "Face Marking",
      "FaceTattooOpacity": "Marking Opacity",
      "BodyHairStyle": "Coverage",
      "BodyHairIntensity": "Body Hair",
      "FrecklesStyle": "Freckle Pattern",
      "FrecklesIntensity": "Freckles",
      "LipstickIntensity": "Lipstick",
      "BlushIntensity": "Blush",
      "EyeshadowIntensity": "Eyeshadow",
      "EyelinerIntensity": "Eyeliner",
      "SaltPepper_Mix": "Graying",
      "Face_Fat": "Cheek Fullness",
      "Face_Gaunt": "Cheek Hollow",
      "Face_Asymmetry": "Asymmetry",
      "Face_Layer1_Mix": "Layer 1 Detail Mix",
      "Sculpt_BrowRidge": "Brow Ridge",
      "Sculpt_EyeSize": "Eye Size",
      "Sculpt_EyeTilt": "Eye Tilt",
      "Sculpt_EyeSpacing": "Eye Spacing",
      "Sculpt_NoseLength": "Nose Length",
      "Sculpt_NoseWidth": "Nose Width",
      "Sculpt_NoseBridge": "Nose Bridge",
      "Sculpt_LipFullness": "Lip Fullness",
      "Sculpt_MouthWidth": "Mouth Width",
      "Sculpt_Cheekbone": "Cheekbones",
      "Sculpt_JawWidth": "Jaw Width",
      "Sculpt_ChinLength": "Chin Length",
      "Sculpt_ChinProjection": "Chin Depth",
      "Sculpt_EarSize": "Ear Size",
      "Expr_02_Squint": "Squint",
      "EyeBlink": "Blink Both",
      "EyeBlink_L": "Blink Left",
      "EyeBlink_R": "Blink Right",
      "Expr_BrowUp": "Brow Raise",
      "Expr_BrowDown": "Brow Furrow"
    },

    SWATCHES: {
      "Hair_Tint_RGB":       ["#171515", "#2d231c", "#4c3322", "#72492b", "#8a2924", "#b5b1ab", "#e2dfd8"],
      "SaltPepper_Tint_RGB": ["#5c5f66", "#878b94", "#b8bcc4", "#e3e6ed"],
      "SkinTintRGB":         ["#fff5eb", "#f7e0cb", "#e6c3a3", "#cfa07a", "#ad7b55", "#7a5236"],
      "IrisColor":           ["#3d2415", "#694524", "#2c4c63", "#3d6647", "#6f7780", "#8c2b27", "#b5913d"],
      "ScleraColor":         ["#f2ede8", "#ede2d5", "#e8d8d8", "#d6ccc2"],
      "TattooInkColor":      ["#2e3d47", "#1a1c20", "#8c1f24", "#c49a38", "#225c4b"],
      "LipstickColor":       ["#ad434e", "#8f1d28", "#c46868", "#7a303a", "#d4857a"],
      "BlushColor":          ["#d66b6b", "#c95868", "#db8a74", "#b54c54"],
      "EyeshadowColor":      ["#5e3d44", "#4a3c35", "#3d4c54", "#6e4638", "#2d2834"],
      "EyelinerColor":       ["#1a1a1f", "#3b2720", "#222b38", "#541c24"]
    },

    PHYSIQUE_PRESETS: [
      { id: "lean",     label: "Lean",     fat: 0.05, muscle: 0.15 },
      { id: "average",  label: "Average",  fat: 0.50, muscle: 0.00 },
      { id: "athletic", label: "Athletic", fat: 0.45, muscle: 0.85 },
      { id: "heavy",    label: "Heavy",    fat: 0.92, muscle: 0.10 },
      { id: "titan",    label: "Titan",    fat: 0.90, muscle: 1.00 }
    ],

    FACE_ARCHETYPES: [
      { id: "default",  label: "Balanced Base", weights: {} },
      { id: "easian",   label: "East Asian",    weights: { SubId_EARef_01: 0.65, SubId_EAStr_02: 0.35 } },
      { id: "steppe",   label: "Steppe",        weights: { SubId_Steppe_01: 0.70, SubId_Steppe_03: 0.30 } },
      { id: "med",      label: "Western Silk",  weights: { SubId_Med_01: 0.65, SubId_Med_03: 0.30 } },
      { id: "north",    label: "Northern",      weights: { SubId_NEuro_01: 0.65, SubId_NEuro_04: 0.30 } },
      { id: "martial",  label: "Rugged Master", weights: { SubId_Steppe_02: 0.45, SubId_EARef_03: 0.45, Face_Asymmetry: 0.25 } }
    ],

    EXPRESSIONS: [
      { id: "neutral",  label: "Neutral",    param: null },
      { id: "stern",    label: "Stern",      param: "Expr_01_Stern" },
      { id: "serene",   label: "Serene",     param: "Expr_03_Serene" },
      { id: "smirk",    label: "Smirk",      param: "Expr_04_Smirk" },
      { id: "smile",    label: "Smile",      param: "Expr_Smile" },
      { id: "anger",    label: "Anger",      param: "Expr_Anger" },
      { id: "scream",   label: "Battle Cry", param: "Expr_BattleScream" },
      { id: "pain",     label: "Pain",       param: "Expr_Pain" },
      { id: "surprise", label: "Surprise",   param: "Expr_Surprise" }
    ],

    SCULPT_GROUPS: [
      { title: "Eyes & Brow",  params: ["Sculpt_BrowRidge", "Sculpt_EyeSize", "Sculpt_EyeTilt", "Sculpt_EyeSpacing"] },
      { title: "Nose",         params: ["Sculpt_NoseLength", "Sculpt_NoseWidth", "Sculpt_NoseBridge"] },
      { title: "Mouth & Chin", params: ["Sculpt_LipFullness", "Sculpt_MouthWidth", "Sculpt_ChinLength", "Sculpt_ChinProjection"] },
      { title: "Jaw & Ears",   params: ["Sculpt_JawWidth", "Sculpt_Cheekbone", "Sculpt_EarSize"] }
    ],

    MK_PRESETS: [
      { id: "none",     label: "Natural",  lip: 0.00, lipC: "#ad434e", blu: 0.00, bluC: "#d66b6b", shd: 0.00, shdC: "#5e3d44", lin: 0.00, linC: "#1a1a1f" },
      { id: "maiden",   label: "Maiden",   lip: 0.55, lipC: "#c46868", blu: 0.42, bluC: "#db8a74", shd: 0.30, shdC: "#6e4638", lin: 0.48, linC: "#3b2720" },
      { id: "empress",  label: "Empress",  lip: 0.88, lipC: "#8f1d28", blu: 0.48, bluC: "#c95868", shd: 0.58, shdC: "#5e3d44", lin: 0.88, linC: "#1a1a1f" },
      { id: "assassin", label: "Shadow",   lip: 0.62, lipC: "#7a303a", blu: 0.22, bluC: "#b54c54", shd: 0.72, shdC: "#2d2834", lin: 0.92, linC: "#1a1a1f" },
      { id: "jade",     label: "Jade",     lip: 0.48, lipC: "#ad434e", blu: 0.32, bluC: "#d66b6b", shd: 0.60, shdC: "#3d4c54", lin: 0.76, linC: "#222b38" }
    ],

    DYE_PRESETS: [
      { id: "Default",  label: "Original Fabric",  s: 0.0, c1: "#ffffff", c2: "#ffffff", c3: "#ffffff" },
      { id: "Jade",     label: "Imperial Jade",    s: 1.0, c1: "#2a8ea0", c2: "#e8bc42", c3: "#282834" },
      { id: "Gold",     label: "Sovereign Gold",   s: 1.0, c1: "#c89b32", c2: "#542220", c3: "#201e24" },
      { id: "Obsidian", label: "Obsidian Crimson", s: 1.0, c1: "#282a32", c2: "#9e2428", c3: "#c9a648" },
      { id: "Amethyst", label: "Shadow Amethyst",  s: 1.0, c1: "#683c94", c2: "#d4b468", c3: "#24202c" },
      { id: "Bamboo",   label: "Bamboo Grove",     s: 1.0, c1: "#3a784c", c2: "#ccb276", c3: "#2a2622" }
    ],

    BODY_TATS: [
      { id: "0", label: "None" },
      { id: "1", label: "Back Dragon" },
      { id: "2", label: "Chest Seal" },
      { id: "3", label: "Martial Bands" },
      { id: "4", label: "Spine Meridian" },
      { id: "5", label: "Shoulder Flames" },
      { id: "6", label: "Forearm Seals" },
      { id: "7", label: "Heart Sigil" },
      { id: "8", label: "Cloud Waves" }
    ],

    FACE_TATS: [
      { id: "0", label: "None" },
      { id: "1", label: "Forehead Lotus (Huadian)" },
      { id: "2", label: "Cheek Seal" },
      { id: "3", label: "Jaw Talisman" },
      { id: "4", label: "Eye Wing Marks" }
    ],

    BODY_HAIR_STYLES: [
      { id: "0", label: "Light Chest" },
      { id: "1", label: "Chest & Belly" },
      { id: "2", label: "Athletic Full" },
      { id: "3", label: "Rugged Warrior" },
      { id: "4", label: "Arms & Legs" }
    ],

    IRIS_PATTERNS: [
      { id: "0", label: "Classic Radiating" },
      { id: "1", label: "Soft Mist" },
      { id: "2", label: "Deep Crypts" },
      { id: "3", label: "Starburst" },
      { id: "4", label: "Sharp Fiber" },
      { id: "5", label: "Tiger Ring" },
      { id: "6", label: "Storm Web" },
      { id: "7", label: "Mystic Halo" },
      { id: "8", label: "Jade Lotus" }
    ],

    NPC_REGIONS: [
      { id: "Any",                label: "Any Region (Random)" },
      { id: "Jiangnan",           label: "Jiangnan — Refined East" },
      { id: "CentralPlains",      label: "Central Plains — Zhongyuan" },
      { id: "Sichuan",            label: "Sichuan — Highlands" },
      { id: "NorthernFrostlands", label: "Northern Frostlands" },
      { id: "WesternDesert",      label: "Western Desert — Xiyu" },
      { id: "SouthernJungle",     label: "Southern Jungle — Nanjiang" },
      { id: "PirateCoast",        label: "Pirate Coast — Cosmopolitan" }
    ],

    NPC_ARCHETYPES: [
      { id: "SectDisciple",  label: "Sect Disciple" },
      { id: "IronBodyBrute", label: "Iron Brute" },
      { id: "SwiftAssassin", label: "Assassin" },
      { id: "Scholar",       label: "Scholar" },
      { id: "AgedElder",     label: "Aged Elder" }
    ],

    SHORT_REGION_LABELS: {
      "Jiangnan": "Jiangnan",
      "CentralPlains": "Central Plains",
      "Sichuan": "Sichuan",
      "NorthernFrostlands": "N. Frostlands",
      "WesternDesert": "W. Desert",
      "SouthernJungle": "S. Jungle",
      "PirateCoast": "Pirate Coast",
      "Any": "Any"
    },

    SHORT_ARCH_LABELS: {
      "SectDisciple": "Sect Disciple",
      "IronBodyBrute": "Iron Brute",
      "SwiftAssassin": "Assassin",
      "Scholar": "Scholar",
      "AgedElder": "Aged Elder"
    },

    hasKawaiiPhysics: function (opt) {
      return !!opt && KAWAII_PHYSICS_TOKENS.some((tok) => opt.indexOf(tok) !== -1);
    }
  };
})(window);
