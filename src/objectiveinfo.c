#include "common.h"
#include "static/mapinfo.h"

#include "objectiveinfo.h"
#include "objectives.h"

/* Campaign landmarks. Slots match the game's secondary objectives.
   The last point stays in place until the game retires the objective. */
#define CHAIN(points, label)        { points, ARRAY_COUNT(points), label, false }
#define STRICT_CHAIN(points, label) { points, ARRAY_COUNT(points), label, true }

/* Mean Streets */

static const ObjectiveWaypoint sSurvivors[] = {
    { -25983, -19200, -3000, "ELEVATOR SWITCH", .sprite = 957 },
    { -26400, -18176, -4800, "ELEVATOR", .proximity = 150 },
    /* Exit through the grate halfway down the shaft. Dropping to the bottom can kill Duke. */
    { -27904, -19950, 120000, "GRATE", .proximity = 115 },
    /* All three grates lead to the same drop. Sector 614 is the pool after the transfer. */
    { -28672, -20736, 185595, "FLOOR OPENING", .landing = 614, .waitForLanding = true },
    { -6016, -1500, -65792, "STREET", .proximity = 500 },
    { -3100, -19800, -63744, "CHECKPOINT", .proximity = 900 },
    /* The wreck blocks the direct approach. The survivors are upstairs at Duke Burger. */
    { 28416, -4608, -63600, "SIDE STREET", .proximity = 1050 },
    { 37888, 18432, -55000, "DUKE BURGER", .proximity = 700 },
    { 30808, 16473, -80127 },
};

static const ObjectiveWaypoint sRendezvous[] = {
    { -14867, 475, -63744 },
};

static const ObjectiveWaypoint sSubstation[] = {
    { -33676, 27580, -87431 },
    { 7909, 40247, -194815 },
};

static const ObjectiveWaypoint sTunnel[] = {
    { -790, 39290, -90456 },
    { 20031, 39725, -55551 },
    { 50179, 20348, -37120 },
    { 52902, -18230, -10495 },
};

/* Liberty or Death */

static const ObjectiveWaypoint sStatueEntrance[] = {
    { -26899, -19735, 5000 },
    { -26899, -19735, 40000 },
    { 41807, -23629, 34560 },
};

static const ObjectiveWaypoint sOverflowKey[] = {
    { 48341, -12571, 54016, "GATE CONTROL", .sprite = 1133 },
    { 59195, -2038, 72448, .key = 1 },
};

static const ObjectiveWaypoint sPumpControls[] = {
    { 41731, -22922, 34560, "DOOR CONTROL", .sprite = 1140 },
    { 32705, 6500, 81664 },
    { 27400, 12538, 157606 },
    { 22612, 2995, 177551, "DESTROY" },
    { 16954, 1934, 98048, "PUMPING STATION KEY", .key = 3 },
    { 40051, 11803, 81664, "STATION ACCESS", .sprite = 242 },
    { 49097, 6633, 79616, "PUMP CONTROLS" },
};

static const ObjectiveWaypoint sServiceElevator[] = {
    { 32630, 18100, 126720, "SERVICE TUNNEL" },
    { 32540, 24669, 126270, "SERVICE TUNNEL" },
    { 24874, 33618, 160512, "SERVICE PASS" },
    { 26154, 25631, 160512, "SERVICE PASS", .key = 2 },
    { 36800, 34125, 126720, .sprite = 762 },
    { 36689, 36384, -59648, "VISITOR CENTER" },
};

static const ObjectiveWaypoint sElevatorOverride[] = {
    { 15463, 35779, -82176, .sprite = 1138 },
    /* The outside panel calls the lift. The switch inside takes Duke to the head. */
    { 28928, 47584, -59648, "ELEVATOR", .sprite = 129 },
    { -26886, 43143, -373440, "TIME MACHINE" },
};

/* Nuclear Winter */

/* Entering the survivors' area reveals all three cells together. */
static const ObjectiveWaypoint sSignsOfLife[] = {
    { 24064, 46080, -53504, .proximity = 900 },
};

static const ObjectiveWaypoint sPowerCellAlpha[] = {
    { 20473, 39236, -54936 },
    /* Upstairs is directly above the lobby. The stairs are at the far end of the east corridor. */
    { 30464, 33792, -57600, "STAIRS", .proximity = 170, .landing = 165 },
    { 21278, 27628, -109823 },
    { 18201, 22829, -154880 },
    { 59900, 22112, -37119, .key = 1 },
};

/* Clear the canal ledge and jump to the island in the gap before splitting the two routes. */
#define RUINS                                                                                                          \
    { -9183, 52544, -24777, "POWER CELLS", .proximity = 320, .shared = true },                                         \
        { -37575, 45431, -45773, "POWER CELLS", .landing = 264, .shared = true }

static const ObjectiveWaypoint sPowerCellBeta[] = {
    RUINS,
    { 16444, -30145, -48383, .proximity = 800 },
    { 45993, -44391, -41216 },
    { 41986, -39053, 45581, .key = 2 },
};

static const ObjectiveWaypoint sPowerCellDelta[] = {
    RUINS,
    { -6013, -1529, -62696 },
    { -5280, 3013, -66815 },
    { -5211, -35490, 9620, .key = 3 },
};

static const ObjectiveWaypoint sSignalBeacon[] = {
    { -48858, 1191, -85710 },
    { -50208, 9683, -85248 },
    { -50177, 13212, -155904 },
    { -48697, 10776, -501774 },
    { -46870, 43579, -495872 },
};

/* Wetworld */

static const ObjectiveWaypoint sWetEscape[] = {
    /* The atoll has only a primary goal. Each group ends at the next landmark.
       Diving and surfacing transfer Duke between separate parts of the map. */
    { 38507, -23057, -61622, "SURFACE", .group = 2 },
    { -15990, -36963, -30976, "DOOR", .group = 2 },
    /* Dive toward the pipe mouth. */
    { 38507, -23057, -61622, "SURFACE", .group = 3 },
    { -30060, -44466, 3326, "DIVE", .group = 3 },
    { 23381, -44893, -5142, "PIPE", .group = 3 },
    /* Stay on the pipe until the transfer to the guard tower side. */
    { 38507, -23057, -61622, "SURFACE", .group = 8 },
    { -30060, -44466, 3326, "DIVE", .group = 8 },
    { 23381, -44893, -115085, "SWIM UP", .group = 8, .landing = 314, .waitForLanding = true },
    { 38507, -23057, -61622, "SURFACE", .group = 5 },
    { -30060, -44466, 3326, "DIVE", .group = 5 },
    { 16250, 1700, 17280, "GUARD TOWER KEY", .key = 1, .group = 5 },
    /* Resurface with the key. */
    { 32439, -40015, -69909, "SURFACE", .group = 6 },
    { -25879, -39428, -34048, "SURFACE", .group = 6 },
    /* Break through to the submerged living quarters and follow the passage to the lock. */
    { 38507, -23057, -61622, "SURFACE", .group = 10 },
    { 32439, -40015, -69909, "SURFACE", .group = 10 },
    { -14720, -42043, 5898, "BREAK WALL", .group = 10 },
    { 38507, -23057, -61622, "SURFACE", .group = 11 },
    { 32439, -40015, -69909, "SURFACE", .group = 11 },
    { -20653, -50773, 14105, "PASSAGE", .group = 11 },
    { 38507, -23057, -61622, "SURFACE", .group = 12 },
    { 32439, -40015, -69909, "SURFACE", .group = 12 },
    { -24932, -52377, -12288, "PASSAGE", .group = 12 },
    { 38507, -23057, -61622, "SURFACE", .group = 13 },
    { 32439, -40015, -69909, "SURFACE", .group = 13 },
    { -40172, -48191, -32000, "LOCK", .sprite = 534, .group = 13 },
    { 38507, -23057, -61622, "SURFACE", .group = 14 },
    { 32439, -40015, -69909, "SURFACE", .group = 14 },
    { -34776, -38199, -30976, .group = 14 },
    { 38507, -23057, -61622, "SURFACE", .group = 15 },
    { 32439, -40015, -69909, "SURFACE", .group = 15 },
    { 22860, -36125, -69175, "SURFACE", .group = 15 },
    { -33548, -31408, -38144, .group = 15 },
    /* Open the sluice gate for the final swim to the balloon. */
    { 38507, -23057, -61622, "SURFACE", .group = 16 },
    { 32439, -40015, -69909, "SURFACE", .group = 16 },
    { 22860, -36125, -69175, "SURFACE", .group = 16 },
    { 22149, -29751, -65369, "SURFACE", .group = 16 },
    { -33226, -24917, -37120, "SLUICE SWITCH", .sprite = 610, .group = 16 },
    { -35338, -25362, 2577, "DIVE", .group = 7 },
    { 25378, -23121, -49828, "PASSAGE", .group = 7 },
    { -35338, -25362, 2577, "DIVE", .group = 18 },
    { 20233, -21629, -68705, "SURFACE", .group = 18, .landing = 200, .waitForLanding = true },
    { -40480, -26401, -61696, "BALLOON" },
};

/* Fallout */

static const ObjectiveWaypoint sBadlands[] = {
    { 28172, 36365, 282368, .proximity = 384 },
    { 28161, 30786, 220928, .proximity = 384 },
    { 8795, 12484, 182016, .proximity = 384 },
    { -404, 5460, 304682, .proximity = 384 },
    { -21824, -14872, 311759, .proximity = 384 },
    { -30045, -15692, 315373, .sprite = 900 },
    { -40289, -14891, 297856, "TELEPORT" },
};

static const ObjectiveWaypoint sForceField[] = {
    { -40289, -14891, 297856, "TELEPORT" },
    { -35866, 34083, 101120, "DISABLE GENERATOR" },
};

static const ObjectiveWaypoint sBaseApproach[] = {
    { -27895, 18834, 80640, "ESCAPE" },
    { -27996, -4858, 80640, "ESCAPE" },
    { -2567, 4189, 319414, .proximity = 384 },
    { 9417, 3395, 218041 },
    { 15831, 2683, 214785 },
    { 21468, 2846, 169729 },
    { 22254, 5183, 122624 },
    { 18616, -7069, 18209 },
    { 18447, -8981, 15361 },
};

/* Under Siege */

static const ObjectiveWaypoint sBaseEntrance[] = {
    /* The entrance is below the ice wall. Slide down from the right of the starting ledge. */
    { 19887, -10473, 51840, "ICE CHUTE", .landing = 437 },
    { 13971, -17575, 193280 },
    { -23425, 11314, 193280 },
    { -47043, 11371, 187712, "DESTROY" },
};

static const ObjectiveWaypoint sPowerControl[] = {
    { -26497, 6253, 193213, .sprite = 496 },
    { -23165, -4489, 379648 },
    { -21570, -9261, 379648 },
    { -17792, -7390, 379648 },
    { -14118, -5721, 379648 },
    { -21222, -1792, 379648 },
    { -13465, 625, 379648, .sprite = 332 },
};

static const ObjectiveWaypoint sSideDoor[] = {
    { -21281, -2962, 379648 },
    { -14128, -7133, 379648 },
    { -18952, -7386, 379648 },
    { -22610, -9170, 379648 },
    { -17513, -19998, 379648 },
    { -11879, -33549, 379648, "SIDE DOOR", .sprite = 330 },
};

static const ObjectiveWaypoint sSentryGuns[] = {
    { -43149, -33517, 379648 },
};

/* Dry Town */

static const ObjectiveWaypoint sDetonator[] = {
    { -24738, 11202, -5375 },
    { -23606, 20787, -20735 },
    { -18196, 22974, -38143 },
    { -24139, 18826, -38143 },
    { -25131, 23152, -38143 },
};

static const ObjectiveWaypoint sFuseWire[] = {
    { -16318, 12540, -3328, "HOTEL" },
    { -11305, 18311, -6400, "HOTEL" },
    { 5750, 20773, -29951, "HOTEL KEY" },
    { 1179, 20417, -38143, "HOTEL KEY" },
    { 1002, 27762, -38143, "HOTEL KEY", .key = 1 },
    { 6478, 20752, -8448, "BACK DOOR", .sprite = 1090 },
    { 13451, 7411, -3328 },
};

static const ObjectiveWaypoint sSaloon[] = {
    { 6109, 15685, -6399, "BARN" },
    { -1004, 20043, -8447, "BARN" },
    { -11352, 21619, -3328, "BARN", .proximity = 800 },
    { 12520, 25678, -3328, "BARN" },
    { 34382, 26372, -3328, "BARN" },
    { 32317, 35251, -32000, "SALOON KEY" },
    { 29159, 39886, -27903, "SALOON KEY" },
    { 44015, 45155, -36095, "SALOON KEY", .key = 2 },
    { 15292, 33454, -5375, "MINER 69ER" },
    { 21845, 23834, -5375, "MINER 69ER" },
    { 38619, 15017, -11520, "MINER 69ER" },
};

static const ObjectiveWaypoint sTnt[] = {
    { 44324, 15276, -13568 },
    { 49022, -7377, -8448 },
};

static const ObjectiveWaypoint sBankSafe[] = {
    { 38930, 1227, -50908 },
    { 19052, 12038, -5376 },
    { 16574, 18573, -5376 },
    { 9503, 33943, -6399 },
    /* The switch rides the bank lift. Board it upstairs. */
    { 8877, 40899, -6399, "BANK ELEVATOR", .sprite = 1209 },
    { 9623, 43044, 60161, "VAULT SWITCH", .sprite = 1210 },
    { 11343, 45941, 60161, "VAULT" },
    { 8822, 50008, 60161, "ALIEN PLANS" },
};

/* Jail Break */

static const ObjectiveWaypoint sHelpingHand[] = {
    /* Entering the corridor starts the opening sequence. */
    { -3886, -28298, 8960 },
    { -16078, -29627, 8960, .proximity = 400 },
    { -34803, -36799, 8960, .proximity = 400 },
    /* The two prisoners help Duke operate paired switches. Visit them before the switches. */
    { -39269, -22006, 8960, .proximity = 144 },
    { -30466, -26087, 8960, "SWITCH", .sprite = 1323 },
    { -31775, -23775, 8960, .proximity = 400 },
    { -21027, -20379, 8960, .proximity = 144 },
    { -31988, -38447, 8960, "SWITCH", .sprite = 1325 },
    { -28761, -37929, 8960, "BREAK OUT", .proximity = 400 },
};

static const ObjectiveWaypoint sBreakOut[] = {
    { 15335, -29849, 35584, "EAST WING KEY", .proximity = 400 },
    { 21288, -15897, 35585, "EAST WING KEY" },
    { 26599, -16441, 35585, "EAST WING KEY", .key = 2 },
    { 16823, -28302, 35585, "EAST WING" },
    { 11561, -29704, 35584, "EAST WING", .sprite = 1163 },
    { 6472, -6379, 19520, "SOUTH WING KEY", .key = 5 },
    { -975, -19938, 33536, "SOUTH WING", .sprite = 1166 },
    { -37608, -3437, 33536 },
    { -45508, -2112, 51728 },
};

static const ObjectiveWaypoint sCyborgOrigin[] = {
    { -45508, -2112, 51728 },
    { -20726, 16119, 22764, .proximity = 1024 },
    { -10047, 28245, 59136 },
};

/* Up Ship Creek */

static const ObjectiveWaypoint sRiverboat[] = {
    { 27008, -34688, -19712, "SHUT OFF DEFENCES" },
    { 30255, -36585, -45312, "SHUT OFF DEFENCES", .sprite = 245 },
    { 43803, 39696, 768 },
};

static const ObjectiveWaypoint sLocateExit[] = {
    /* The first pass drops from a guard. The other three are placed in the level. */
    { 41681, -2271, -21759, "LEVEL 1 PASS", .key = 1 },
    { 44614, 35606, 768, "POWER DOWN", .sprite = 305 },
    { 41966, 36703, 768, "TELEPORT" },
    { 41472, 40064, -1280, "TELEPORT" },
    { -16521, 3759, -6400, "ELIMINATE CYBORGS" },
    { -7142, 3128, -6400, "LEVEL 2 PASS", .key = 2 },
    { -5696, 64, -8448, "TELEPORT" },
    { -40435, 1867, -6400, "POWER DOWN", .sprite = 301 },
    /* The rear generator drops both fields in the passage (tag 424). The front pair power side rooms.
       The passage is behind a solid wall, so lead Duke back through the same side door. */
    { -42368, 7424, -6400, "GENERATOR ROOM", .landing = 555 },
    { -41728, 12032, -4096, "DESTROY GENERATORS", .fieldWall = 2074 },
    { -42880, 7424, -6400, "RETURN TO HALL", .landing = 366, .waitForLanding = true },
    { -43759, 14169, -6400, "PASSAGE", .landing = 272 },
    { -33596, 36340, -5376, "LEVEL 3 PASS", .key = 4 },
    { -39633, -14313, -6400, "POWER DOWN", .sprite = 298 },
    { -40667, -18493, -35071, "LEVEL 4 PASS", .key = 5 },
    { -40448, -4480, -8448, "TELEPORT" },
    { 38464, 29120, 768, "POWER DOWN", .sprite = 241 },
    { 40420, 28543, 768, "FORT ROSWELL" },
};

static const ObjectiveWaypoint sTeleport[] = {
    { 40420, 28543, 768 },
    { 10445, 14744, 34560 },
};

/* Fort Roswell */

static const ObjectiveWaypoint sFortApproach[] = {
    { 14848, 53148, 29829, .proximity = 1600 },
    { -6845, 52720, 40704, .proximity = 1600 },
    { -12993, 23365, 9984, .proximity = 1600 },
    { -11657, 3652, 9984, .proximity = 1600 },
    { -14974, -11055, -1280 },
};

static const ObjectiveWaypoint sTraps[] = {
    { -14974, -11055, -1280 },
    { -19353, -21370, -1279, "SURVIVE AMBUSH" },
    /* A player already beyond the barracks has no need to go back for the key. */
    { -19075, -10158, -29952, "BARRACKS KEY", .key = 2, .group = 1 },
    { -34005, -15013, -32000, "BARRACKS", .sprite = 949, .group = 1 },
    { -34352, -31291, -23808, .group = 1 },
    { -24671, -34076, -27904 },
    { -19907, -37312, -22784 },
    { -36918, -45918, -16640, "SWITCH", .sprite = 1044 },
    { -29642, -47742, -16640, "SURVIVE AMBUSH" },
    { -35242, -54689, -35072, .group = 3 },
    { -25224, -55517, -33024, .group = 3 },
    { -21505, -55201, -1280, "SWITCH", .sprite = 1053 },
    { -15627, -39921, -1280, "SURVIVE AMBUSH" },
    { -8096, -30095, -1280, "SURVIVE AMBUSH" },
    { -3606, -35795, -1280 },
    { 434, -38885, -28928 },
    { 11411, -28026, -9472 },
    { 11116, -17790, -20736 },
    { -7884, -23415, -1280, "GUARD TOWER KEY", .key = 1 },
    { 12740, -14690, -28928, "GUARD TOWER", .sprite = 948 },
    { -8361, -11424, -30976 },
    { -10709, -12613, -30976, "SWITCH", .sprite = 1050 },
    { -9271, -17375, -1280, "COURTYARD" },
};

/* Custer enters the courtyard here. His defeat opens the mines. */
static const ObjectiveWaypoint sCuster[] = {
    { -15232, -26496, -1280 },
};

static const ObjectiveWaypoint sMines[] = {
    { -13728, -26523, -1280 },
    { -8059, -26727, 25344 },
};

/* Probing the Depths */

static const ObjectiveWaypoint sFindCart[] = {
    { -26263, 55182, -171564 },
    { -44606, 60441, -18091 },
    { -54976, 58104, -33280 },
};

static const ObjectiveWaypoint sRideCart[] = {
    /* The cart passes this point as the ride starts. */
    { -54976, 58104, -33280, .proximity = 64 },
    { -29766, -54547, 69376, "SHAFT" },
};

static const ObjectiveWaypoint sTurntable[] = {
    { -29766, -54547, 69376 },
    { -20850, -46140, 49920, .sprite = 1097 },
};

static const ObjectiveWaypoint sEarthsCore[] = {
    { -15413, -51161, 64000, .proximity = 64 },
    { -7043, 46722, 207624, "SHAFT" },
    { 1344, 61248, 201215, .proximity = 64 },
    { 1344, -38588, 288263, "EARTH'S CORE" },
};

/* The Whitechapel Killings */

static const ObjectiveWaypoint sSewers[] = {
    { -27850, 6943, 11585, "SEWER" },
    { -27913, 6895, 48192, "SEWER" },
    { -16771, -26324, 171776, "SEWER" },
};

static const ObjectiveWaypoint sWhitechapel[] = {
    /* Duke swims back through the same passage after turning the valve. */
    { -11326, -23856, 179968, "VALVE", .proximity = 400 },
    { -19542, -21338, 179968, "VALVE", .proximity = 400 },
    { -25083, -26352, 179968, "VALVE" },
    { -25827, -32669, 179968, "VALVE", .sprite = 1147, .proximity = 400 },
    { -28359, -25011, 172968, "BLOW" },
    { -24188, -21730, 160131, "BLOW" },
    { -19259, -21244, 178314, "SWIM", .proximity = 400 },
    { -14152, -21263, 178450, "SWIM", .proximity = 400 },
    { -16770, -28964, 176313, "SWIM", .proximity = 400 },
    { -11998, -34434, 142705, "BASEMENT" },
    { -3295, -40636, 64768, "BASEMENT", .proximity = 800 },
    { 7140, -30518, 28416, "BASEMENT" },
    { 14999, -30249, 13057 },
    { 20862, -29421, -5376 },
};

static const ObjectiveWaypoint sParapsyche[] = {
    { 32669, -30146, -5375, "MITRE SQUARE" },
    { 35153, -23073, -5376, "MITRE SQUARE" },
    { 26874, -13911, -5376, "MITRE SQUARE" },
    { 24254, -3599, -5375, "MILLERS COURT" },
    { 31149, -2084, -7424, "ELEVATOR", .sprite = 1263 },
    { 49692, 28529, 107264, "TIME MACHINE", .proximity = 800 },
    { 43857, 32172, 96986, "SEWER" },
    { 41346, 44174, 133376, "SEWER" },
    { 38287, 48281, 133376, "SEWER" },
    { 33120, 48834, 199936, "KILL THE PARAPSYCHE" },
};

static const ObjectiveWaypoint sEvacuate[] = {
    { 38147, 52735, 158464, "EXIT" },
    { 44883, 55872, 158464, "EXIT", .group = 1 },
    { 58165, 39971, 1792, "EXIT", .group = 1 },
};

/* Dawn of the Duke */

static const ObjectiveWaypoint sGraveyard[] = {
    { -25448, -19620, -4000, "CRYPT" },
    { -17939, -19535, -1279, "CRYPT" },
    { -9577, -12957, 49624, "CRYPT" },
    { -2851, -12891, 58112, "CRYPT KEY", .key = 1 },
    { -17970, -20902, -7423, "GRAVEYARD EXIT" },
    { -33623, -30723, -4032, "GRAVEYARD EXIT", .sprite = 992 },
    { -14738, -40924, -6400, "GRAVEYARD EXIT", .sprite = 1127 },
    { -11727, -52769, 12032, "GRAVEYARD EXIT", .proximity = 800 },
    { -6476, -44530, -6400, "GRAVEYARD EXIT" },
    { 2648, -40014, 9984, "GRAVEYARD EXIT" },
    { -10560, -33150, 24320, "CANAL" },
    { 4037, -25447, 1793, "CANAL" },
    { 25479, -13317, 2817, "LADDER" },
};

static const ObjectiveWaypoint sCanals[] = {
    { 25479, -13317, 2817, "LADDER" },
    { 12993, 7986, 4865, "WATER LOCK" },
    { -7211, 10682, -2304, "WATER LOCK" },
    /* Duke can swim past the water lock. Reaching the airfield is enough. */
    { 2681, 2073, 11009, "WATER LOCK", .sprite = 1126, .group = 1 },
    { -17504, 49076, 28416, .group = 1 },
    { -17589, 44589, 28416 },
};

/* Hydrogen Bomb */

static const ObjectiveWaypoint sPromenade[] = {
    { -5609, 4969, 11009 },
    { -4579, 7028, 19520 },
};

static const ObjectiveWaypoint sSkeletonKey[] = {
    { -3047, 1873, -1279 },
    { -2963, -10352, -1279 },
    { 2617, -10606, -1279 },
    { 2543, -18638, -1279 },
    { 2555, -21581, -16639 },
    { 868, -29028, -16639 },
    { 1987, -36172, 4864 },
    { 2039, -41038, 20224 },
    { -4026, -43053, 19201 },
    { -3867, -57331, 25344 },
    { -3289, -59076, 29440, .key = 1 },
};

static const ObjectiveWaypoint sAirplane[] = {
    { -3968, -41779, 20224 },
    { 2085, -39509, 20225 },
    { -3377, -35891, 4865 },
    { 2598, -29062, -16639 },
    { 2764, -20131, -16639 },
    { 2627, -18844, -1280 },
    { 2624, -10629, -1280 },
    { -2979, -10615, -1280 },
    { -3359, 1473, -1280, "UNLOCK DOOR", .sprite = 659 },
    { -4771, 1762, 6848 },
    { 35933, 29282, 110208 },
    { 35933, 29282, 172800 },
    { 35981, 39526, 172800 },
};

/* The Rack */

static const ObjectiveWaypoint sCastleEntrance[] = {
    { -45464, -7857, -6814, "SURFACE", .group = 1 },
    { 16467, -10630, -9000, "SIDE ENTRANCE", .group = 1 },
};

static const ObjectiveWaypoint sCastleExplore[] = {
    { 25937, -21797, -6400, "DUNGEON" },
    { 27232, -23822, 21248, "DUNGEON" },
    { 31375, -22487, 39680, "DUNGEON" },
    { 31650, -31888, 51480, "DUNGEON" },
    { 42507, -33571, 47872, "COURTYARD KEY", .key = 1 },
    { 27699, -7620, -9472, "COURTYARD ENTRANCE", .sprite = 624 },
    { 42629, 2336, -6293, "GREAT HALL KEY", .key = 2 },
    { 36898, -6495, -6400, "GREAT HALL ENTRANCE", .sprite = 625 },
    /* Either library approach leads to the rock. */
    { 39725, -14833, -27903, "LIBRARY", .group = 2 },
    { 39807, -6384, -39168, "LIBRARY", .group = 2 },
    { 41079, -1451, -39168, "CATAPULT ROCK", .key = 3 },
    { 44485, -25982, -6400, "USE CATAPULT", .sprite = 628 },
    { 35270, -19481, -39168, "CASTLE" },
    { 30248, -19446, -35072, "CASTLE" },
    { 24344, -17157, -35072, "DEFEAT CYBORG" },
    { 25082, -17984, -35072, "CYBORG HEAD", .key = 4 },
    { 16693, -24726, -39167, "HIDDEN ENTRANCE", .sprite = 116 },
    { 18381, -30360, -17664, "EXIT" },
    { 20473, -33583, 19200, "EXIT" },
};

/* Going Down */

static const ObjectiveWaypoint sExploreHold[] = {
    { -33279, 7056, -6400, "FIRST CLASS" },
    { -29553, 2826, -6400, "FIRST CLASS" },
    { -22653, 2837, -6400, "FIRST CLASS" },
    { -13713, -12759, -6399, "ELEVATOR", .sprite = 791 },
    { 22870, -11907, 67329, "BATHS" },
    { 23055, -14325, 67329, "BATHS" },
    { 26543, -19449, 67329, "BATHS" },
    { 24355, -24711, 67329, "THIRD CLASS KEY", .key = 1 },
    { 23224, -9982, 67329, "THIRD CLASS ENTRANCE", .sprite = 788 },
    { 22906, -2424, 94976, "ENGINE ROOM" },
    { 23457, 5292, 94976, "ENGINE ROOM" },
    { 24886, 9979, 94976, "ENGINE ROOM" },
    { 24199, 15018, 94976, "ELEVATOR", .sprite = 793 },
    { 47899, 35066, 172224, "ENGINE ROOM" },
    { 37106, 42654, 200448, "DESTROY" },
    { 41223, 46915, 216832, "SINK SHIP" },
};

static const ObjectiveWaypoint sSinkShip[] = {
    { 41223, 46915, 216832 },
    { 42760, 51913, 216832 },
    { 44761, 53136, 216832 },
    { 48130, 56294, 218944 },
};

static const ObjectiveWaypoint sEscapePortal[] = {
    /* Escape retraces the route through both elevators as the ship floods. */
    { 44759, 53198, 213283 },
    { 42681, 48567, 214078 },
    { 39558, 46847, 213380 },
    { 37168, 41922, 192099 },
    { 49325, 34187, 170518, "ELEVATOR" },
    { 22868, 15850, 94977, "THIRD CLASS" },
    { 24949, 9291, 94977, "THIRD CLASS" },
    { 23352, 4961, 92736, "THIRD CLASS" },
    { 22798, -2931, 96834, "THIRD CLASS" },
    { 21434, -10774, 67328, "ELEVATOR" },
    { -12451, -13568, -6400, "FIRST CLASS" },
    { -22709, 2859, -7146, "FIRST CLASS" },
    { -29849, 2714, -6454, "FIRST CLASS" },
    { -33286, 8079, -5964, "TIME PORTAL" },
    { -21141, 25614, -84818, "TIME PORTAL" },
};

/* Brainstorm */

static const ObjectiveWaypoint sLifeSupport[] = {
    { -4617, -4082, -3328 },
    { -12298, 48, 27392 },
    { -8037, 1223, 9965 },
    { 3664, 6347, 26347 },
    { 19544, 14197, 43776, "SHUT DOWN", .sprite = 394 },
    { 18108, 6376, 45824, "SURVIVE BROODLINGS" },
    { 21733, -3216, 43549 },
    /* Entering this chamber trips the return sequence. The way back crosses the approach. */
    { 21760, -8448, 45824, .proximity = 384 },
    { 13965, -3387, 42820 },
    { 8404, -5947, 45824 },
    { 3526, 880, 43768 },
    { -6884, 7700, 75520 },
    { -1810, 15602, 75520 },
    /* These three switches open consecutive doors (621 through 623) to the last switch. */
    { -3970, 27407, 79120, "SWITCH", .sprite = 349, .group = 1 },
    { 644, 20237, 76858, "SWITCH", .sprite = 350, .group = 1 },
    { 3211, 24142, 59172, "SWITCH", .sprite = 348, .group = 1 },
    { -1793, 34594, 75520, "FINAL SWITCH", .sprite = 347 },
    { -8743, 21427, 54720, "DESTROY" },
    { -7663, 29422, 67328, "ESCAPE" },
    { -7718, 32610, 67168, "ESCAPE" },
};

/* The Brothers Nukem */

static const ObjectiveWaypoint sEvilDukes[] = {
    { -3776, 31712, -97535 },
    { -2763, 43043, -92477 },
    { 17795, 27212, 8960 },
    { -3075, 20221, 63232 },
    { -19038, 3017, 63232 },
    { -31256, -1616, 99584, "SURVIVE AMBUSH", .proximity = 1200 },
    { -33419, -3638, 116481 },
    { -32157, -17354, 116481 },
    { -30470, -17375, 98368 },
    { -13865, -49124, 63233, "SURVIVE AMBUSH", .proximity = 1200 },
};

static const ObjectiveWaypoint sShuttlecraft[] = {
    { -13865, -49124, 63233 },
    { -13440, -59648, 25344 },
    { 24230, -46810, -6400 },
    { 28601, -46851, -6400 },
    { 28482, -26662, -6400 },
};

/* Alien Mother */

static const ObjectiveWaypoint sShuttleKey[] = {
    { -15262, 37053, -6400, "DEFEAT ENFORCERS", .key = 1 },
    { -13560, 30289, -30976, "SCANNER", .sprite = 540 },
    { -16145, 27504, -30976, "COMMAND CENTER", .proximity = 800 },
};

static const ObjectiveWaypoint sForcefields[] = {
    { -21626, 21270, -30976, "COMMAND CENTER" },
    { -20104, 2109, -32000, "COMMAND CENTER" },
    { -19877, 15188, -32000, "COMMAND CENTER" },
    { -16564, 16024, -33024, "COMMAND CENTER" },
    { -936, 17919, -32000, "COMMAND CENTER" },
    /* The second head fits the scanner outside the teleporter. */
    { 643, 17997, -32000, "DEFEAT CYBORG", .key = 3 },
    { 3001, 16346, -32000, "SCANNER", .sprite = 758 },
    { 2436, 14511, -30976, "COMMAND CENTER" },
    { 6400, 7168, -33024, "TELEPORT" },
    { 50465, -27763, 414465, "NURSERY" },
    { 37847, -25363, 406272, "NURSERY" },
    { 37914, -18716, 406272, "NURSERY" },
    { 37405, -13956, 398080, "NURSERY" },
    { 39053, -14914, 398080, "NURSERY" },
    { 42530, -12046, 401802, "NURSERY" },
    { 48656, -12280, 454036, "NURSERY" },
    { 52631, -10177, 387773, "NURSERY" },
    { 40471, 2879, 362752, "NURSERY" },
    { 37274, 952, 348128, "NURSERY" },
    { 34301, -2478, 348928, "NURSERY" },
    { 37289, -8267, 348523, "BIO-EMITTER", .key = 2 },
};

static const ObjectiveWaypoint sGenerators[] = {
    { 30592, -5472, 344832, "TELEPORT" },
    { 737, 8181, -30976, .sprite = 711 },
    { 2346, 6048, -30976 },
    { -759, 4195, -30976 },
    { -8316, -3140, -30976 },
    { -12940, -3159, -30976 },
    { -11352, -22418, -32000 },
    { 1912, -22528, -34048, "TELEPORT" },
    { -42113, -47817, -281856 },
    { -42166, -45781, -281856, "DEACTIVATE", .sprite = 793 },
    { -45916, -49519, -286214 },
    { -42082, -35550, -364800 },
    { -42051, -37419, -364800, "DEACTIVATE", .sprite = 795 },
    { -48410, -41615, -321928 },
    { -46293, -41564, -321928, "DEACTIVATE", .sprite = 794 },
    { -34110, -38993, -410879, "CHASE ZERO" },
    { -36304, -41641, -412056, "CHASE ZERO" },
    { -41109, -41629, -414736, "CHASE ZERO" },
};

static const ObjectiveChain sChains[NON_DUKEMATCH_MAP_COUNT][OBJECTIVE_SLOTS] = {
    [MAP_MEAN_STREETS] = {
        [1] = CHAIN(sSurvivors, "SURVIVORS"),
        [2] = CHAIN(sRendezvous, "RENDEZVOUS"),
        [3] = CHAIN(sSubstation, "SUBSTATION"),
        [4] = CHAIN(sTunnel, "TUNNEL"),
    },
    [MAP_LIBERTY_OR_DEATH] = {
        [1] = CHAIN(sStatueEntrance, "ENTRANCE"),
        [2] = CHAIN(sOverflowKey, "OVERFLOW KEY"),
        [3] = CHAIN(sPumpControls, "PUMPING STATION"),
        [4] = CHAIN(sServiceElevator, "SERVICE ELEVATOR"),
        [5] = CHAIN(sElevatorOverride, "ELEVATOR OVERRIDE"),
    },
    [MAP_NUCLEAR_WINTER] = {
        [1] = CHAIN(sSignsOfLife, "SIGNS OF LIFE"),
        [2] = CHAIN(sPowerCellAlpha, "POWER CELL ALPHA"),
        [3] = CHAIN(sPowerCellBeta, "POWER CELL BETA"),
        [4] = CHAIN(sPowerCellDelta, "POWER CELL DELTA"),
        [5] = CHAIN(sSignalBeacon, "SIGNAL BEACON"),
    },
    [MAP_WETWORLD] = {
        [1] = CHAIN(sWetEscape, "ESCAPE"),
    },
    [MAP_FALLOUT] = {
        [1] = CHAIN(sBadlands, "EXPLORE"),
        [2] = CHAIN(sForceField, "GENERATOR"),
        [3] = CHAIN(sBaseApproach, "BASE"),
    },
    [MAP_UNDER_SIEGE] = {
        [1] = CHAIN(sBaseEntrance, "ENTRANCE"),
        [2] = CHAIN(sPowerControl, "POWER CONTROL"),
        [3] = CHAIN(sSideDoor, "TIME MACHINE CHAMBER"),
        [4] = CHAIN(sSentryGuns, "SENTRY GUNS"),
    },
    [MAP_DRY_TOWN] = {
        [1] = CHAIN(sDetonator, "PLUNGER"),
        [2] = CHAIN(sFuseWire, "FUSE WIRE"),
        [3] = CHAIN(sSaloon, "SALOON"),
        [4] = CHAIN(sTnt, "TNT"),
        [5] = CHAIN(sBankSafe, "BANK"),
    },
    [MAP_JAIL_BREAK] = {
        [1] = STRICT_CHAIN(sHelpingHand, "HELPING HAND"),
        [2] = STRICT_CHAIN(sBreakOut, "BREAK OUT"),
        [3] = STRICT_CHAIN(sCyborgOrigin, "CYBORGS"),
    },
    [MAP_UP_SHIP_CREEK] = {
        [1] = STRICT_CHAIN(sRiverboat, "RIVERBOAT"),
        [2] = CHAIN(sLocateExit, "EXIT"),
        [3] = CHAIN(sTeleport, "FORT ROSWELL"),
    },
    [MAP_FORT_ROSWELL] = {
        [1] = CHAIN(sFortApproach, "FORT ROSWELL"),
        [2] = CHAIN(sTraps, "FORT ROSWELL"),
        [3] = CHAIN(sCuster, "CUSTER"),
        [4] = CHAIN(sMines, "MINES"),
    },
    [MAP_PROBING_THE_DEPTHS] = {
        [1] = CHAIN(sFindCart, "MINE CART"),
        [2] = CHAIN(sRideCart, "MINE CART"),
        [3] = CHAIN(sTurntable, "TURNTABLE SWITCH"),
        [4] = CHAIN(sEarthsCore, "MINE CART"),
    },
    [MAP_THE_WHITECHAPEL_KILLINGS] = {
        [1] = STRICT_CHAIN(sSewers, "SEWERS"),
        [2] = STRICT_CHAIN(sWhitechapel, "WHITECHAPEL"),
        [3] = STRICT_CHAIN(sParapsyche, "PARAPSYCHE"),
        [4] = STRICT_CHAIN(sEvacuate, "EVACUATE"),
    },
    [MAP_DAWN_OF_THE_DUKE] = {
        [1] = STRICT_CHAIN(sGraveyard, "CANAL"),
        [2] = CHAIN(sCanals, "AIRFIELD"),
    },
    [MAP_HYDROGEN_BOMB] = {
        [1] = CHAIN(sPromenade, "PROMENADE"),
        [2] = CHAIN(sSkeletonKey, "SKELETON KEY"),
        [3] = CHAIN(sAirplane, "AIRPLANE"),
    },
    [MAP_THE_RACK] = {
        [1] = CHAIN(sCastleEntrance, "CASTLE"),
        [2] = CHAIN(sCastleExplore, "ALIEN BRAIN"),
    },
    [MAP_GOING_DOWN_THE_RACK] = {
        [1] = CHAIN(sExploreHold, "HOLD"),
        [2] = CHAIN(sSinkShip, "SINK SHIP"),
        [3] = STRICT_CHAIN(sEscapePortal, "ESCAPE"),
    },
    [MAP_BRAINSTORM] = {
        [1] = CHAIN(sLifeSupport, "LIFE SUPPORT"),
    },
    [MAP_THE_BROTHERS_NUKEM] = {
        [1] = CHAIN(sEvilDukes, "EVIL DUKES"),
        [2] = CHAIN(sShuttlecraft, "SHUTTLECRAFT"),
    },
    [MAP_ALIEN_MOTHER] = {
        [1] = CHAIN(sShuttleKey, "SHUTTLE KEY"),
        [2] = CHAIN(sForcefields, "FORCEFIELDS"),
        [3] = CHAIN(sGenerators, "GENERATORS"),
    },
};

const ObjectiveChain *objectiveinfo_find(s16 map, s32 slot)
{
    if ((map < 0) || (map >= NON_DUKEMATCH_MAP_COUNT) || (slot < 1) || (slot >= OBJECTIVE_SLOTS))
        return NULL;
    const ObjectiveChain *chain = &sChains[map][slot];
    return chain->count ? chain : NULL;
}
