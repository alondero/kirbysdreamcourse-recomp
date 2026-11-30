/* Preview poses address tiles in the verified USA cartridge. No decoded
 * pixels are stored outside the current process. */
enum {
    kPoseSize = 24,
    kWhispyWidth = 48, kWhispyHeight = 64,
    kKrackoWidth = 48, kKrackoHeight = 32,
    kGordoWidth = 24, kGordoHeight = 32,
};
static uint32_t tee_pose[kPoseSize * kPoseSize];
static uint32_t enemy_poses[16][kPoseSize * kPoseSize];
static uint32_t transformer_pose[kPoseSize * kPoseSize];
static uint32_t whispy_pose[kWhispyWidth * kWhispyHeight];
static uint32_t kracko_pose[kKrackoWidth * kKrackoHeight];
static uint32_t gordo_pose[kGordoWidth * kGordoHeight];
static bool gordo_pose_ready;

static void PosePalette(uint32_t colors[16], const uint8_t *rom, unsigned offset)
{
    for (unsigned i = 1; i < 16; ++i)
        colors[i] = Color(KdcReadWord(rom, offset + 2*i));
}

static void DecodePoseTile(uint32_t *dst, int stride, const uint8_t *tile,
                           const uint32_t colors[16], bool flip)
{
    for (int y = 0; y < 8; ++y) {
        const uint8_t *p = tile + 2*y;
        for (int x = 0; x < 8; ++x) {
            int bit = flip ? x : 7-x;
            unsigned ink = ((p[0] >> bit) & 1) | (((p[1] >> bit) & 1) << 1) |
                (((p[16] >> bit) & 1) << 2) | (((p[17] >> bit) & 1) << 3);
            if (ink) dst[y*stride+x] = colors[ink];
        }
    }
}

static void DecodeSmallPose(uint32_t *dst, const uint8_t *art,
                            const uint32_t colors[16], bool enemy)
{
    /* In the guest's $82:B93F enemy DMA strips, the first strip holds
     * the top row and the bottom-left pair. The next holds the rest. */
    static const uint8_t enemy_tiles[] = {0, 1, 2, 5, 6, 7, 3, 4, 8};
    for (int i = 0; i < 9; ++i) {
        int tile = enemy ? enemy_tiles[i] : i;
        DecodePoseTile(dst + (i/3*8)*kPoseSize + i%3*8, kPoseSize,
                       art + 32*tile, colors, false);
    }
}

typedef struct {
    uint8_t x, y, size;
    bool flip;
    uint32_t tiles[4];
} KdcEditorPosePart;

static void DecodePoseParts(uint32_t *dst, int stride, const uint8_t *art,
                             const uint32_t colors[16], const KdcEditorPosePart *parts,
                             unsigned count)
{
    /* Lower OAM entries draw in front. Decode in reverse OAM order. */
    while (count) {
        const KdcEditorPosePart *part = &parts[--count];
        int tiles = part->size / 8;
        for (int y = 0; y < tiles; ++y)
            for (int x = 0; x < tiles; ++x) {
                unsigned offset = part->tiles[y*tiles+x];
                if (!offset) continue;
                int column = part->flip ? tiles-1-x : x;
                DecodePoseTile(dst + (part->y + 8*y)*stride + part->x + 8*column,
                               stride, art + offset, colors, part->flip);
            }
    }
}

static void PreparePoses(const uint8_t *rom)
{
    uint32_t colors[16];
    PosePalette(colors, rom, 0xc4100);
    DecodeSmallPose(tee_pose, rom + 0x6e26c, colors, false);
    for (unsigned i = 0; i < sizeof(enemy_poses)/sizeof(*enemy_poses); ++i) {
        /* Long source addresses split across the guest's two DMA tables. */
        unsigned bank = rom[0x1399f + i] & 0x7f;
        unsigned address = KdcReadWord(rom, 0x1393f + 2*i) & 0x7fff;
        PosePalette(colors, rom, i == 0x0f ? 0xc4942 : 0xc41a0); /* UFO has its own palette. */
        DecodeSmallPose(enemy_poses[i], rom + bank*0x8000 + address, colors, true);
    }
    PosePalette(colors, rom, 0xc41a0);
    DecodeSmallPose(transformer_pose, rom + 0x9541d, colors, true);

    /* Sprite part coordinates and ROM references from the stock map 63
     * and map 144 OAM layouts. Shadows are separate sprites. */
    static const KdcEditorPosePart whispy[] = {
        {16, 32, 16, false, {0x925c7, 0x925e7, 0x927c7, 0x927e7}},
        {8, 48, 16, true, {0x926c7, 0x926e7, 0x928c7, 0x928e7}},
        {0, 16, 16, true, {0x92587, 0x925a7, 0x92787, 0x927a7}},
        {0, 0, 16, false, {0, 0x926a7, 0x92887, 0x928a7}},
        {16, 0, 16, false, {0x92487, 0x924a7, 0x92507, 0x92527}},
        {24, 48, 16, false, {0x926c7, 0x926e7, 0x928c7, 0x928e7}},
        {32, 16, 16, false, {0x92587, 0x925a7, 0x92787, 0x927a7}},
        {16, 16, 16, false, {0x92547, 0x92567, 0x92747, 0x92767}},
        {32, 0, 16, false, {0x92447, 0, 0x924c7, 0x924e7}},
    };
    static const KdcEditorPosePart kracko[] = {
        {24, 0, 8, false, {0x92e87}},
        {16, 0, 8, true, {0x92e87}},
        {0, 16, 16, true, {0x93047, 0x93067, 0x93247, 0x93267}},
        {0, 0, 16, true, {0x93007, 0, 0x93207, 0x93227}},
        {32, 16, 16, false, {0x93047, 0x93067, 0x93247, 0x93267}},
        {32, 0, 16, false, {0x93007, 0, 0x93207, 0x93227}},
        {16, 8, 8, true, {0x93147}},
        {16, 24, 8, true, {0x931a7}},
        {16, 16, 8, true, {0x92fa7}},
        {24, 8, 8, false, {0x93147}},
        {24, 24, 8, false, {0x931a7}},
        {24, 16, 8, false, {0x92fa7}},
    };
    PosePalette(colors, rom, 0xc41c0);
    DecodePoseParts(whispy_pose, kWhispyWidth, rom, colors, whispy,
                    sizeof(whispy)/sizeof(*whispy));
    /* The guest overlays six Kracko colors on Whispy's palette slot. */
    for (unsigned i = 2; i < 8; ++i)
        colors[i] = Color(KdcReadWord(rom, 0xc5cf8 + 2*(i-2)));
    DecodePoseParts(kracko_pose, kKrackoWidth, rom, colors, kracko,
                    sizeof(kracko)/sizeof(*kracko));

    /* Map 10's Gordo pose uses the common compressed OBJ character set. */
    static const KdcEditorPosePart gordo[] = {
        {1, 13, 8, false, {0x2b60}},
        {16, 16, 8, false, {0x2880}},
        {0, 16, 16, false, {0x2840, 0x2860, 0x2a40, 0x2a60}},
        {16, 8, 8, false, {0x28a0}},
        {16, 24, 8, false, {0x2a80}},
        {0, 0, 16, false, {0x2800, 0x2820, 0x2a00, 0x2a20}},
    };
    uint8_t obj[0x3400];
    if (LoadStream(rom, 0x6ca0a, obj, sizeof(obj))) {
        PosePalette(colors, rom, 0xc4160);
        DecodePoseParts(gordo_pose, kGordoWidth, obj, colors, gordo,
                        sizeof(gordo)/sizeof(*gordo));
        gordo_pose_ready = true;
    }
}

const uint32_t *KdcEditorObjectPose(unsigned object, int *width, int *height)
{
    const uint32_t *pixels;
    int w = kPoseSize, h = kPoseSize;
    if (object >= 0x50 && object <= 0x52) object -= 3;
    if (object == 0x0c) pixels = tee_pose;
    else if (object >= 0x40 && object <= 0x4f) pixels = enemy_poses[object-0x40];
    else if (object == 0x57) pixels = transformer_pose;
    else if (object == 0x02) {
        pixels = whispy_pose;
        w = kWhispyWidth;
        h = kWhispyHeight;
    } else if (object >= 0x80 && object <= 0x97 && gordo_pose_ready) {
        pixels = gordo_pose;
        w = kGordoWidth;
        h = kGordoHeight;
    } else if (object >= 0xac && object <= 0xae) {
        pixels = kracko_pose;
        w = kKrackoWidth;
        h = kKrackoHeight;
    } else {
        return NULL;
    }
    if (width) *width = w;
    if (height) *height = h;
    return pixels;
}
