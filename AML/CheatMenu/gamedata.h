// CheatMenu - data game GTA SA (Android 2.10): kendaraan, senjata, skin, daftar cheat versi mobile.
#pragma once

// ---------------------------------------------------------------- kendaraan (ID model 400-611)
enum { VC_CAR, VC_BIKE, VC_BOAT, VC_PLANE, VC_HELI, VC_OTHER, VC_COUNT };
struct VehDef { short id; unsigned char cat; const char* name; };
static const char* const kVehCatNames[VC_COUNT] = { "Mobil", "Motor & sepeda", "Perahu", "Pesawat", "Helikopter", "RC & trailer" };
// kereta (449, 537, 538, 569, 570, 590) tidak bisa dibuat CCheat::VehicleCheat -> tidak dimasukkan
static const VehDef kVehicles[] = {
    {400,0,"Landstalker"},{401,0,"Bravura"},{402,0,"Buffalo"},{403,0,"Linerunner"},{404,0,"Perennial"},{405,0,"Sentinel"},
    {406,0,"Dumper"},{407,0,"Firetruck"},{408,0,"Trashmaster"},{409,0,"Stretch"},{410,0,"Manana"},{411,0,"Infernus"},
    {412,0,"Voodoo"},{413,0,"Pony"},{414,0,"Mule"},{415,0,"Cheetah"},{416,0,"Ambulance"},{417,4,"Leviathan"},
    {418,0,"Moonbeam"},{419,0,"Esperanto"},{420,0,"Taxi"},{421,0,"Washington"},{422,0,"Bobcat"},{423,0,"Mr Whoopee"},
    {424,0,"BF Injection"},{425,4,"Hunter"},{426,0,"Premier"},{427,0,"Enforcer"},{428,0,"Securicar"},{429,0,"Banshee"},
    {430,2,"Predator"},{431,0,"Bus"},{432,0,"Rhino"},{433,0,"Barracks"},{434,0,"Hotknife"},{435,5,"Trailer 1"},
    {436,0,"Previon"},{437,0,"Coach"},{438,0,"Cabbie"},{439,0,"Stallion"},{440,0,"Rumpo"},{441,5,"RC Bandit"},
    {442,0,"Romero"},{443,0,"Packer"},{444,0,"Monster"},{445,0,"Admiral"},{446,2,"Squalo"},{447,4,"Seasparrow"},
    {448,1,"Pizzaboy"},{450,5,"Trailer 2"},{451,0,"Turismo"},{452,2,"Speeder"},{453,2,"Reefer"},{454,2,"Tropic"},
    {455,0,"Flatbed"},{456,0,"Yankee"},{457,0,"Caddy"},{458,0,"Solair"},{459,0,"RC Van"},{460,3,"Skimmer"},
    {461,1,"PCJ-600"},{462,1,"Faggio"},{463,1,"Freeway"},{464,5,"RC Baron"},{465,5,"RC Raider"},{466,0,"Glendale"},
    {467,0,"Oceanic"},{468,1,"Sanchez"},{469,4,"Sparrow"},{470,0,"Patriot"},{471,1,"Quad"},{472,2,"Coastguard"},
    {473,2,"Dinghy"},{474,0,"Hermes"},{475,0,"Sabre"},{476,3,"Rustler"},{477,0,"ZR-350"},{478,0,"Walton"},
    {479,0,"Regina"},{480,0,"Comet"},{481,1,"BMX"},{482,0,"Burrito"},{483,0,"Camper"},{484,2,"Marquis"},
    {485,0,"Baggage"},{486,0,"Dozer"},{487,4,"Maverick"},{488,4,"News Chopper"},{489,0,"Rancher"},{490,0,"FBI Rancher"},
    {491,0,"Virgo"},{492,0,"Greenwood"},{493,2,"Jetmax"},{494,0,"Hotring"},{495,0,"Sandking"},{496,0,"Blista Compact"},
    {497,4,"Police Maverick"},{498,0,"Boxville"},{499,0,"Benson"},{500,0,"Mesa"},{501,5,"RC Goblin"},{502,0,"Hotring A"},
    {503,0,"Hotring B"},{504,0,"Bloodring"},{505,0,"Rancher Lure"},{506,0,"Super GT"},{507,0,"Elegant"},{508,0,"Journey"},
    {509,1,"Bike"},{510,1,"Mountain Bike"},{511,3,"Beagle"},{512,3,"Cropduster"},{513,3,"Stuntplane"},{514,0,"Tanker"},
    {515,0,"Roadtrain"},{516,0,"Nebula"},{517,0,"Majestic"},{518,0,"Buccaneer"},{519,3,"Shamal"},{520,3,"Hydra"},
    {521,1,"FCR-900"},{522,1,"NRG-500"},{523,1,"HPV1000"},{524,0,"Cement Truck"},{525,0,"Towtruck"},{526,0,"Fortune"},
    {527,0,"Cadrona"},{528,0,"FBI Truck"},{529,0,"Willard"},{530,0,"Forklift"},{531,0,"Tractor"},{532,0,"Combine"},
    {533,0,"Feltzer"},{534,0,"Remington"},{535,0,"Slamvan"},{536,0,"Blade"},{539,2,"Vortex"},{540,0,"Vincent"},
    {541,0,"Bullet"},{542,0,"Clover"},{543,0,"Sadler"},{544,0,"Firetruck LA"},{545,0,"Hustler"},{546,0,"Intruder"},
    {547,0,"Primo"},{548,4,"Cargobob"},{549,0,"Tampa"},{550,0,"Sunrise"},{551,0,"Merit"},{552,0,"Utility Van"},
    {553,3,"Nevada"},{554,0,"Yosemite"},{555,0,"Windsor"},{556,0,"Monster A"},{557,0,"Monster B"},{558,0,"Uranus"},
    {559,0,"Jester"},{560,0,"Sultan"},{561,0,"Stratum"},{562,0,"Elegy"},{563,4,"Raindance"},{564,5,"RC Tiger"},
    {565,0,"Flash"},{566,0,"Tahoma"},{567,0,"Savanna"},{568,0,"Bandito"},{571,0,"Kart"},{572,0,"Mower"},
    {573,0,"Dune"},{574,0,"Sweeper"},{575,0,"Broadway"},{576,0,"Tornado"},{577,3,"AT-400"},{578,0,"DFT-30"},
    {579,0,"Huntley"},{580,0,"Stafford"},{581,1,"BF-400"},{582,0,"Newsvan"},{583,0,"Tug"},{584,5,"Trailer Tanker"},
    {585,0,"Emperor"},{586,1,"Wayfarer"},{587,0,"Euros"},{588,0,"Hotdog"},{589,0,"Club"},{591,5,"Trailer 3"},
    {592,3,"Andromada"},{593,3,"Dodo"},{594,5,"RC Cam"},{595,2,"Launch"},{596,0,"Police LS"},{597,0,"Police SF"},
    {598,0,"Police LV"},{599,0,"Police Ranger"},{600,0,"Picador"},{601,0,"S.W.A.T."},{602,0,"Alpha"},{603,0,"Phoenix"},
    {604,0,"Glendale rusak"},{605,0,"Sadler rusak"},{606,5,"Trailer bagasi A"},{607,5,"Trailer bagasi B"},
    {608,5,"Tangga pesawat"},{609,0,"Boxburg"},{610,5,"Trailer tani"},{611,5,"Trailer utilitas"},
};
static const int kVehicleCount = (int)(sizeof(kVehicles) / sizeof(kVehicles[0]));

// ---------------------------------------------------------------- senjata (eWeaponType -> model, amunisi)
enum { WC_MELEE, WC_GIFT, WC_THROW, WC_PISTOL, WC_SHOTGUN, WC_SMG, WC_RIFLE, WC_HEAVY, WC_OTHER, WC_COUNT };
static const char* const kWeapCatNames[WC_COUNT] = { "Jarak dekat", "Hadiah", "Lempar", "Pistol", "Shotgun", "SMG", "Senapan", "Berat", "Lainnya" };
struct WeapDef { int type; int model; int ammo; unsigned char cat; const char* name; };
static const WeapDef kWeapons[] = {
    {1,331,1,WC_MELEE,"Brass knuckle"},{2,333,1,WC_MELEE,"Stik golf"},{3,334,1,WC_MELEE,"Pentungan"},
    {4,335,1,WC_MELEE,"Pisau"},{5,336,1,WC_MELEE,"Pemukul bisbol"},{6,337,1,WC_MELEE,"Sekop"},
    {7,338,1,WC_MELEE,"Stik biliar"},{8,339,1,WC_MELEE,"Katana"},{9,341,1,WC_MELEE,"Gergaji mesin"},
    {10,321,1,WC_GIFT,"Dildo ungu"},{11,322,1,WC_GIFT,"Dildo"},{12,323,1,WC_GIFT,"Vibrator"},
    {13,324,1,WC_GIFT,"Vibrator perak"},{14,325,1,WC_GIFT,"Bunga"},{15,326,1,WC_GIFT,"Tongkat"},
    {16,342,25,WC_THROW,"Granat"},{17,343,25,WC_THROW,"Gas air mata"},{18,344,25,WC_THROW,"Molotov"},
    {39,363,25,WC_THROW,"Satchel (+detonator)"},
    {22,346,500,WC_PISTOL,"Pistol"},{23,347,500,WC_PISTOL,"Pistol peredam"},{24,348,500,WC_PISTOL,"Desert Eagle"},
    {25,349,300,WC_SHOTGUN,"Shotgun"},{26,350,300,WC_SHOTGUN,"Sawn-off"},{27,351,300,WC_SHOTGUN,"Combat shotgun"},
    {28,352,1000,WC_SMG,"Micro Uzi"},{29,353,1000,WC_SMG,"MP5"},{32,372,1000,WC_SMG,"Tec-9"},
    {30,355,1000,WC_RIFLE,"AK-47"},{31,356,1000,WC_RIFLE,"M4"},{33,357,200,WC_RIFLE,"Country rifle"},
    {34,358,200,WC_RIFLE,"Sniper"},
    {35,359,50,WC_HEAVY,"RPG"},{36,360,50,WC_HEAVY,"Heat-seeker"},{37,361,2000,WC_HEAVY,"Flamethrower"},
    {38,362,2000,WC_HEAVY,"Minigun"},
    {41,365,2000,WC_OTHER,"Pilox"},{42,366,2000,WC_OTHER,"Pemadam api"},{43,367,100,WC_OTHER,"Kamera"},
    {44,368,1,WC_OTHER,"Kacamata malam"},{45,369,1,WC_OTHER,"Kacamata panas"},{46,371,1,WC_OTHER,"Parasut"},
};
static const int kWeaponCount = (int)(sizeof(kWeapons) / sizeof(kWeapons[0]));
static const int kDetonatorType = 40, kDetonatorModel = 364;

// ---------------------------------------------------------------- skin pemain (ID model ped 0-299, 74 tidak ada)
static const char* const kSkinModels[300] = {
    "CJ","TRUTH","MACCER","ANDRE","BBTHIN","BB","EMMET","MALE01","JANITOR","BFORI","BFOST","VBFYCRP","BFYRI","BFYST",
    "BMORI","BMOST","BMYAP","BMYBU","BMYBE","BMYDJ","BMYRI","BMYCR","BMYST","WMYBMX","WBDYG1","WBDYG2","WMYBP","WMYCON",
    "BMYDRUG","WMYDRUG","HMYDRUG","DWFOLC","DWMOLC1","DWMOLC2","DWMYLC1","HMOGAR","WMYGOL1","WMYGOL2","HFORI","HFOST",
    "HFYRI","HFYST","JETHRO","HMORI","HMOST","HMYBE","HMYRI","HMYCR","HMYST","OMOKUNG","WMYMECH","BMYMOUN","WMYMOUN",
    "OFORI","OFOST","OFYRI","OFYST","OMORI","OMOST","OMYRI","OMYST","WMYPLT","WMOPJ","BFYPRO","HFYPRO","KENDL","BMYPOL1",
    "BMYPOL2","WMOPREA","SBFYST","WMOSCI","WMYSGRD","SWMYHP1","SWMYHP2","","SWFOPRO","WFYSTEW","SWMOTR1","WMOTR1",
    "BMOTR1","VBMYBOX","VWMYBOX","VHMYELV","VBMYELV","VIMYELV","VWFYPRO","RYDER3","VWFYST1","WFORI","WFOST","WFYJG",
    "WFYRI","WFYRO","WFYST","WMORI","WMOST","WMYJG","WMYLG","WMYRI","WMYRO","WMYCR","WMYST","BALLAS1","BALLAS2","BALLAS3",
    "FAM1","FAM2","FAM3","LSV1","LSV2","LSV3","MAFFA","MAFFB","MAFBOSS","VLA1","VLA2","VLA3","TRIADA","TRIADB","SINDACO",
    "TRIBOSS","DNB1","DNB2","DNB3","VMAFF1","VMAFF2","VMAFF3","VMAFF4","DNMYLC","DNFOLC1","DNFOLC2","DNFYLC","DNMOLC1",
    "DNMOLC2","SBMOTR2","SWMOTR2","SBMYTR3","SWMOTR3","WFYBE","BFYBE","HFYBE","SOFYBU","SBMYST","SBMYCR","BMYCG",
    "WFYCRK","HMYCM","WMYBU","BFYBU","SMOKEV","WFYBU","DWFYLC1","WFYPRO","WMYCONB","WMYBE","WMYPIZZ","BMOBAR","CWFYHB",
    "CWMOFR","CWMOHB1","CWMOHB2","CWMYFR","CWMYHB1","BMYBOUN","WMYBOUN","WMOMIB","BMYMIB","WMYBELL","BMOCHIL","SOFYRI",
    "SOMYST","VWMYBJD","VWFYCRP","SFR1","SFR2","SFR3","BMYBAR","WMYBAR","WFYSEX","WMYAMMO","BMYTATT","VWMYCR","VBMOCD",
    "VBMYCR","VHMYCR","SBMYRI","SOMYRI","SOMYBU","SWMYST","WMYVA","COPGRL3","GUNGRL3","MECGRL3","NURGRL3","CROGRL3",
    "GANGRL3","CWFOFR","CWFOHB","CWFYFR1","CWFYFR2","CWMYHB2","DWFYLC2","DWMYLC2","OMYKARA","WMYKARA","WFYBURG","VWMYCD",
    "VHFYPRO","SUZIE","OMONOOD","OMOBOAT","WFYCLOT","VWMOTR1","VWMOTR2","VWFYWAI","SBFORI","SWFYRI","WMYCLOT","SBFOST",
    "SBFYRI","SBMOCD","SBMORI","SBMOST","SHMYCR","SOFORI","SOFOST","SOFYST","SOMOBU","SOMORI","SOMOST","SWMOTR5",
    "SWFORI","SWFOST","SWFYST","SWMOCD","SWMORI","SWMOST","SHFYPRO","SBFYPRO","SWMOTR4","SWMYRI","SMYST","SMYST2",
    "SFYPRO","VBFYST2","VBFYPRO","VHFYST3","BIKERA","BIKERB","BMYPIMP","SWMYCR","WFYLG","WMYVA2","BMOSEC","BIKDRUG",
    "WMYCH","SBFYSTR","SWFYSTR","HECK1","HECK2","BMYCON","WMYCD1","BMOCD","VWFYWA2","WMOICE","TENPEN","PULASKI",
    "HERNANDEZ","DWAYNE","SMOKE","SWEET","RYDER","FORELLI","TBONE","LAEMT1","LVEMT1","SFEMT1","LAFD1","LVFD1","SFFD1",
    "LAPD1","SFPD1","LVPD1","CSHER","LAPDM1","SWAT","FBI","ARMY","DSHER","ZERO","ROSE","PAUL","CESAR","OGLOC","WUZIMU",
    "TORINO","JIZZY","MADDOGG","CAT","CLAUDE",
};


// Karakter cerita: tidak punya ID model sendiri, dimuat lewat slot karakter khusus (seperti skrip CLEO Skin Selector)
struct SpecialSkin { short id; const char* dff; const char* name; };
static const SpecialSkin kSpecialSkins[] = {
    {1,"TRUTH","The Truth"},{2,"MACCER","Maccer"},{3,"ANDRE","Andre"},{4,"BBTHIN","Big Bear kurus"},{5,"BB","Big Bear"},
    {6,"EMMET","Emmet"},{8,"JANITOR","Petugas kebersihan"},{42,"JETHRO","Jethro"},{65,"KENDL","Kendl"},
    {86,"RYDER3","Ryder bertopeng"},{119,"SINDACO","Sindacco"},{149,"SMOKEV","Big Smoke (rompi)"},{208,"SUZIE","Suzie"},
    {265,"TENPEN","Tenpenny"},{266,"PULASKI","Pulaski"},{267,"HERN","Hernandez"},{268,"DWAYNE","Dwaine"},
    {269,"SMOKE","Big Smoke"},{270,"SWEET","Sweet"},{271,"RYDER2","Ryder"},{272,"FORELLI","Forelli"},
    {273,"TBONE","T-Bone Mendez"},{289,"ZERO","Zero"},{290,"ROSE","Rosenberg"},{291,"PAUL","Kent Paul"},
    {292,"CESAR","Cesar"},{293,"OGLOC","OG Loc"},{294,"WUZIMU","Woozie"},{295,"TORINO","Toreno"},{296,"JIZZY","Jizzy"},
    {297,"MADDOGG","Madd Dogg"},{298,"CAT","Catalina"},{299,"CLAUDE","Claude"},
};
static const int kSpecialSkinCount = (int)(sizeof(kSpecialSkins) / sizeof(kSpecialSkins[0]));
static inline const SpecialSkin* FindSpecialSkin(int id)
{
    for (int i = 0; i < kSpecialSkinCount; i++) if (kSpecialSkins[i].id == id) return &kSpecialSkins[i];
    return nullptr;
}

// ---------------------------------------------------------------- cuaca (eWeatherType 0-22)
static const char* const kWeatherNames[23] = {
    "LS sangat cerah", "LS cerah", "LS berasap terik", "LS berasap", "LS mendung", "SF cerah", "SF sangat cerah",
    "SF mendung", "SF hujan", "SF kabut", "LV cerah", "LV sangat cerah", "LV mendung", "Desa sangat cerah",
    "Desa cerah", "Desa mendung", "Desa hujan", "Gurun sangat cerah", "Gurun cerah", "Badai pasir", "Bawah air",
    "Interior 1", "Interior 2",
};

// ---------------------------------------------------------------- 100 cheat game versi mobile (urutan CCheat::m_aCheatFunctions)
// Urutan mobile berbeda dari PC: ada paket senjata 4 dan 5 saklar debug sebelum HESOYAM (indeks 10, PC 3).
// Dicek dari disassembly libGTASA 2.10: nama fungsi CCheat urut sesuai indeks, dan pembaca tiap flag
// (mis. 41 dibaca CAutomobile::ProcessBuoyancy = mobil di atas air, 62 CPhysical::ApplyCollision = mobil terpental,
// 69 ComputeWillKillPed = kebal peluru, 73 NotWantedCheat, 81 DrivebyCheat, 87/88 CStats respek/daya tarik).
// toggle = cheat menyala/mati lewat flag m_aCheatsActive[i] (statusnya ditampilkan).
enum { CC_ACTIVE, CC_PLAYER, CC_WEAPON, CC_VEHICLE, CC_SPAWN, CC_WORLD, CC_TOWN, CC_DEBUG, CC_COUNT };
static const char* const kCheatCatNames[CC_COUNT] = {
    "Yang aktif", "Pemain", "Senjata", "Kendaraan", "Spawn", "Cuaca & waktu", "Warga & kota", "Debug" };
struct CheatDef { const char* label; bool toggle; unsigned char cat; };
static const CheatDef kCheats[100] = {
    {"Paket senjata 1",false,CC_WEAPON},{"Paket senjata 2",false,CC_WEAPON},{"Paket senjata 3",false,CC_WEAPON},
    {"Paket senjata 4",false,CC_WEAPON},{"Maju 4 jam",false,CC_WORLD},{"Saklar lewati skrip",false,CC_DEBUG},
    {"Saklar tampil tombol",false,CC_DEBUG},{"Saklar kebal (debug)",false,CC_DEBUG},{"Saklar ketuk-bidik",false,CC_DEBUG},
    {"Saklar tampil bidikan",false,CC_DEBUG},
    {"Darah, armor & $250rb",false,CC_PLAYER},{"Naikkan bintang polisi",false,CC_PLAYER},{"Turunkan bintang polisi",false,CC_PLAYER},
    {"Cuaca cerah",false,CC_WORLD},{"Cuaca sangat cerah",false,CC_WORLD},{"Cuaca mendung",false,CC_WORLD},
    {"Cuaca hujan",false,CC_WORLD},{"Cuaca kabut",false,CC_WORLD},{"Jam berjalan cepat",true,CC_WORLD},
    {"Gameplay lebih cepat",false,CC_WORLD},{"Gameplay lebih lambat",false,CC_WORLD},
    {"Kekacauan (warga saling serang)",true,CC_TOWN},{"Warga menyerang pemain",true,CC_TOWN},{"Warga bersenjata",true,CC_TOWN},
    {"Spawn Rhino (tank)",false,CC_SPAWN},{"Spawn Bloodring Banger",false,CC_SPAWN},{"Spawn Rancher balap",false,CC_SPAWN},
    {"Spawn Hotring A",false,CC_SPAWN},{"Spawn Hotring B",false,CC_SPAWN},{"Spawn Romero (jenazah)",false,CC_SPAWN},
    {"Spawn Stretch (limosin)",false,CC_SPAWN},{"Spawn Trashmaster",false,CC_SPAWN},{"Spawn Caddy (golf)",false,CC_SPAWN},
    {"Ledakkan semua mobil",false,CC_VEHICLE},{"Mobil tak terlihat (roda saja)",true,CC_VEHICLE},
    {"Handling sempurna",true,CC_VEHICLE},{"Bunuh diri",false,CC_PLAYER},{"Lampu lalu lintas hijau",true,CC_VEHICLE},
    {"Pengemudi ugal-ugalan",true,CC_VEHICLE},{"Lalu lintas pink",true,CC_VEHICLE},{"Lalu lintas hitam",true,CC_VEHICLE},
    {"Mobil jalan di atas air",true,CC_VEHICLE},{"Perahu terbang",true,CC_VEHICLE},
    {"Gemuk maksimal",false,CC_PLAYER},{"Otot maksimal",false,CC_PLAYER},{"Skill judi maksimal",false,CC_PLAYER},
    {"Kurus",false,CC_PLAYER},
    {"Elvis di mana-mana",true,CC_TOWN},{"Warga kostum (Village People)",true,CC_TOWN},{"Pesta pantai",true,CC_TOWN},
    {"Anggota geng di mana-mana",true,CC_TOWN},{"Kota dikuasai geng",true,CC_TOWN},{"Tema ninja",true,CC_TOWN},
    {"Tema mucikari",true,CC_TOWN},
    {"Lalu lintas mobil jelek",true,CC_VEHICLE},{"Lalu lintas mobil cepat",true,CC_VEHICLE},{"Mobil terbang",true,CC_VEHICLE},
    {"Lompatan sepeda tinggi",true,CC_VEHICLE},{"Spawn Hydra",false,CC_SPAWN},{"Spawn Vortex",false,CC_SPAWN},
    {"Mobil meledak saat ditabrak",true,CC_VEHICLE},{"Nitro semua mobil",true,CC_VEHICLE},
    {"Mobil terpental saat ditabrak",true,CC_VEHICLE},
    {"Selalu tengah malam",true,CC_WORLD},{"Langit senja oranye",true,CC_WORLD},{"Badai",false,CC_WORLD},
    {"Badai pasir",false,CC_WORLD},{"Predator",false,CC_TOWN},{"Lompat super",true,CC_PLAYER},
    {"Kebal peluru (darah tak habis)",true,CC_PLAYER},{"Napas tak terbatas",true,CC_PLAYER},{"Parasut",false,CC_WEAPON},
    {"Jetpack",false,CC_WEAPON},{"Tidak pernah dicari polisi",true,CC_PLAYER},{"Bintang polisi 6",false,CC_PLAYER},
    {"Pukulan super",true,CC_PLAYER},{"Tidak pernah lapar",true,CC_PLAYER},{"Kerusuhan",true,CC_TOWN},
    {"Tema rumah hantu",true,CC_TOWN},{"Mode adrenalin",true,CC_TOWN},{"Amunisi tak terbatas",true,CC_WEAPON},
    {"Bidik bebas saat menyetir",true,CC_WEAPON},{"Tanah tandus (tanpa warga)",true,CC_TOWN},
    {"Invasi warga desa",true,CC_TOWN},{"Rekrut warga (pistol)",true,CC_TOWN},{"Rekrut warga (AK-47)",true,CC_TOWN},
    {"Rekrut warga (roket)",true,CC_TOWN},{"Respek maksimal",true,CC_PLAYER},{"Daya tarik maksimal",true,CC_PLAYER},
    {"Stamina maksimal",false,CC_PLAYER},{"Skill senjata maksimal",false,CC_PLAYER},{"Skill kendaraan maksimal",false,CC_PLAYER},
    {"Spawn Hunter",false,CC_SPAWN},{"Spawn Quad",false,CC_SPAWN},{"Spawn truk tangki",false,CC_SPAWN},
    {"Spawn Dozer",false,CC_SPAWN},{"Spawn Stuntplane",false,CC_SPAWN},{"Spawn Monster truck",false,CC_SPAWN},
    {"Pelacur membayar",true,CC_TOWN},{"Taksi bernitro",true,CC_VEHICLE},
};
// Indeks yang dipakai baris khusus di tab lain
enum { GC_WEAPON1 = 0, GC_WEAPON2 = 1, GC_WEAPON3 = 2, GC_WEAPON4 = 3, GC_HESOYAM = 10, GC_BLOWUP = 33, GC_HANDLING = 35, GC_SUICIDE = 36,
       GC_CARSWATER = 41, GC_BOATSFLY = 42, GC_FAT = 43, GC_MUSCLE = 44, GC_SKINNY = 46, GC_CARSFLY = 56, GC_NITRO = 61,
       GC_MEGAJUMP = 68, GC_GOD = 69, GC_SCUBA = 70, GC_PARACHUTE = 71, GC_JETPACK = 72, GC_NEVERWANTED = 73,
       GC_MEGAPUNCH = 75, GC_NOHUNGER = 76, GC_INFAMMO = 80, GC_DRIVEBY = 81, GC_STAMINA = 89 };
