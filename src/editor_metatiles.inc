/* Original character indices, flips and palettes adapted from KDCEditor
 * (Devin Acker, MIT). See THIRD_PARTY_ATTRIBUTION.md for the revision.
 * Zero is transparent. These words index art in the loaded cartridge. */

static const Metatile terrain[] = {
    {0x01, 0x0, { /* flat, nothing */
        [2] = {     0,      0, 0x1c1e, 0x1c1f, 0x5c1f, 0x5c1e,      0,      0},
        [3] = {0x1c1c, 0x1c1d, 0x5c21, 0x5c20, 0x1c20, 0x1c21, 0x5c1d, 0x5c1c},
        [4] = {0x1cb6, 0x1c1b, 0xdc21, 0xdc20, 0x9c20, 0x9c21, 0x1c16, 0x1cb7},
        [5] = {0x1cb4, 0x1c01, 0x1c18, 0x1c19, 0x1c14, 0x1c15, 0x1c02, 0x1cb5},
    }},
    {0x01, 0x1, { /* flat, flat */
        [2] = {     0,      0, 0xdc21, 0xdc20, 0x9c20, 0x9c21,      0,      0},
        [3] = {0x1c20, 0x1c21,      0,      0,      0,      0, 0x5c21, 0x5c20},
    }},
    {0x01, 0x4, { /* flat, slopeSouth */
        [2] = {     0,      0, 0xdc15, 0xdc14, 0x1c26, 0x1c27,      0,      0},
        [3] = {0x1c91, 0xdc16,      0,      0,      0,      0, 0x1c28, 0x1c29},
    }},
    {0x01, 0x5, { /* flat, slopeEast */
        [2] = {     0,      0, 0xdc4f, 0xdc4e, 0xdc19, 0xdc18,      0,      0},
        [3] = {0xdc51, 0xdc50,      0,      0,      0,      0, 0xdc1b, 0x1c90},
    }},
    {0x01, 0x6, { /* flat, slopeNorth */
        [2] = {     0,      0,      0,      0, 0x1c48, 0x1c49,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x1c4a, 0x1c4b},
    }},
    {0x01, 0x7, { /* flat, slopeWest */
        [2] = {     0,      0, 0x1c40, 0x1c41,      0,      0,      0,      0},
        [3] = {0x1c3a, 0x1c3b,      0,      0,      0,      0,      0,      0},
    }},
    {0x01, 0x9, { /* flat, slopeNorthAndEastInner */
        [2] = {     0,      0,      0,      0, 0xdc8e, 0xdc8d,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x1c4a, 0x1c4b},
    }},
    {0x01, 0xd, { /* flat, slopeNorthAndEastOuter */
        [2] = {     0,      0, 0xdc4f, 0xdc4e, 0xdc19, 0xdc18,      0,      0},
        [3] = {0xdc51, 0xdc50,      0,      0,      0,      0, 0xdc1b, 0x1c90},
    }},
    {0x01, 0xb, { /* flat, slopeSouthAndWestInner */
        [2] = {     0,      0, 0xdc8c, 0xdc8b,      0,      0,      0,      0},
        [3] = {0x1c3a, 0x1c3b,      0,      0,      0,      0,      0,      0},
    }},
    {0x01, 0xf, { /* flat, slopeSouthAndWestOuter */
        [2] = {     0,      0, 0xdc15, 0xdc14, 0x1c26, 0x1c27,      0,      0},
        [3] = {0x1c91, 0xdc16,      0,      0,      0,      0, 0x1c28, 0x1c29},
    }},
    {0x01, -1, { /* flat, wall */
        [2] = {     0,      0, 0xdc15, 0xdc14, 0xdc19, 0xdc18,      0,      0},
        [3] = {0xdc17, 0xdc16,      0,      0,      0,      0, 0xdc1b, 0xdc1a},
    }},
    {0x02, 0x0, { /* slopesUp, nothing */
        [4] = {     0,      0, 0x1c36, 0x1c37, 0x1c78, 0x1c79,      0,      0},
        [5] = {0x1c32, 0x1c33, 0x1c34, 0x1c35, 0x1c58, 0x1c59, 0x1c3c, 0x1c3d},
        [6] = {0x1cba, 0x1c2f, 0x1c0a, 0x1c2b, 0x1c53, 0x1c06, 0x1c56, 0x1cbb},
        [7] = {     0,      0, 0x1c30, 0x1c31, 0x1c54, 0x1c55,      0,      0},
    }},
    {0x03, 0x0, { /* slopesDown, nothing */
        [2] = {     0,      0, 0x1c7e, 0x1c7f, 0x1c93, 0x1c94,      0,      0},
        [3] = {0x1c80, 0x1c81, 0x1c06, 0xdc53, 0xdc2b, 0x1c0a, 0x1c95, 0x1c96},
        [4] = {0xdc8e, 0xdc8d, 0xdc59, 0xdc58, 0xdc35, 0xdc34, 0xdc8c, 0xdc8b},
        [5] = {     0, 0x1c01, 0xdc6b, 0xdc6a, 0x1c64, 0x1c65,      0,      0},
    }},
    {0x04, 0x0, { /* slopeSouth, nothing */
        [2] = {     0,      0,      0, 0x1c89, 0x1c93, 0x1c94,      0,      0},
        [3] = {     0,      0, 0x1c8a, 0x1c2b, 0xdc2b, 0x1c0a, 0x1c95, 0x1c96},
        [4] = {     0, 0x1c8a, 0x1c2c, 0x1c2d, 0x1c09, 0x1c2a, 0xdc2a, 0x1cc0},
        [5] = {0x1c89, 0x1c2a, 0xdc2a, 0x1c09, 0xdc2d, 0xdc2c, 0x1c23, 0x1cb5},
        [6] = {0x1cba, 0x1c2f, 0x1c0a, 0x1c2b, 0xdc2b, 0x1cd9,      0,      0},
        [7] = {     0,      0, 0x1c30, 0x1c31, 0x1cd0,      0,      0,      0},
    }},
    {0x04, 0x1, { /* slopeSouth, flat */
        [2] = {     0,      0,      0, 0xdc91, 0xdc29, 0xdc28,      0,      0},
        [3] = {     0,      0, 0xdc23,      0,      0,      0, 0xdc27, 0xdc26},
        [4] = {0x1c02, 0xdc23,      0,      0,      0,      0,      0,      0},
        [5] = {0xdc22,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0x04, 0x4, { /* slopeSouth, slopeSouth */
        [2] = {     0,      0,      0, 0x1c09, 0xdc2d, 0xdc2c,      0,      0},
        [3] = {     0,      0, 0x1c0a,      0,      0,      0, 0x1c2c, 0x1c2d},
        [4] = {0xdc2b, 0x1c0a,      0,      0,      0,      0,      0,      0},
        [5] = {0x1c09,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0x04, 0x5, { /* slopeSouth, slopeEast */
        [2] = {     0,      0,      0, 0x1ca9, 0xdc31, 0xdc30,      0,      0},
        [3] = {     0,      0, 0xdc23,      0,      0,      0, 0xdc2f, 0x1caa},
        [4] = {0x1c02, 0xdc23,      0,      0,      0,      0,      0,      0},
        [5] = {0xdc22,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0x04, 0x6, { /* slopeSouth, slopeNorth */
        [2] = {     0,      0,      0,      0, 0xdc4d, 0xdc4c,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0xdc47, 0xdc46},
    }},
    {0x04, 0xf, { /* slopeSouth, slopeSouthAndWestOuter */
        [2] = {     0,      0,      0, 0x1c35,      0,      0,      0,      0},
        [3] = {     0,      0, 0x1c0a,      0,      0,      0,      0,      0},
        [4] = {0xdc2b, 0x1c0a,      0,      0,      0,      0,      0,      0},
        [5] = {0x1c09,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0x04, 0x9, { /* slopeSouth, slopeNorthAndEastInner */
        [2] = {     0,      0,      0,      0, 0x1eec, 0x1eed,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0xdc47, 0xdc46},
    }},
    {0x04, 0x18, { /* slopeSouth, slopeSoutheastFull */
        [2] = {     0,      0,      0, 0xccf7,      0,      0,      0,      0},
        [3] = {     0,      0, 0xccf8,      0,      0,      0,      0,      0},
        [4] = {0x0ce8, 0xccf8,      0,      0,      0,      0,      0,      0},
        [5] = {0xccf7,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0x04, 0x1b, { /* slopeSouth, slopeSouthwestFull */
        [2] = {     0,      0,      0, 0xccf9,      0,      0,      0,      0},
        [3] = {     0,      0, 0xccfa,      0,      0,      0,      0,      0},
        [4] = {0xcce5, 0xccfa,      0,      0,      0,      0,      0,      0},
        [5] = {0xccf9,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0x04, -1, { /* slopeSouth, wall */
        [2] = {     0,      0,      0, 0xdcd0, 0xdc31, 0xdc30,      0,      0},
        [3] = {     0,      0, 0xdcd9,      0,      0,      0, 0xdc2f, 0xdc2e},
        [4] = {0xdcca, 0xdc23,      0,      0,      0,      0,      0,      0},
        [5] = {0xdc22,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0x05, 0x0, { /* slopeEast, nothing */
        [2] = {     0,      0, 0x1c7e, 0x1c7f, 0x1c84,      0,      0,      0},
        [3] = {0x1c80, 0x1c81, 0x1c06, 0xdc53, 0x1c53, 0x1c85,      0,      0},
        [4] = {0x1cc1, 0x1c52, 0xdc52, 0x1c05, 0x1c5c, 0x1c5d, 0x1c85,      0},
        [5] = {0x1cb4, 0xdc75, 0xdc5d, 0xdc5c, 0x1c05, 0x1c52, 0xdc52, 0x1c84},
        [6] = {     0,      0, 0x1cd8, 0xdc53, 0x1c53, 0x1c06, 0x1c56, 0x1cbb},
        [7] = {     0,      0,      0, 0x1cce, 0x1c54, 0x1c55,      0,      0},
    }},
    {0x05, 0x1, { /* slopeEast, flat */
        [2] = {     0,      0, 0x1c50, 0x1c51, 0xdc90,      0,      0,      0},
        [3] = {0x1c4e, 0x1c4f,      0,      0,      0, 0x1c75,      0,      0},
        [4] = {     0,      0,      0,      0,      0,      0, 0x1c75, 0x1ccd},
        [5] = {     0,      0,      0,      0,      0,      0,      0, 0x1c74},
    }},
    {0x05, 0x4, { /* slopeEast, slopeSouth */
        [2] = {     0,      0, 0xdc55, 0xdc54, 0xdcaa,      0,      0,      0},
        [3] = {0xdca9, 0xdc56,      0,      0,      0, 0x1c75,      0,      0},
        [4] = {     0,      0,      0,      0,      0,      0, 0x1c75, 0x1c01},
        [5] = {     0,      0,      0,      0,      0,      0,      0, 0x1c74},
    }},
    {0x05, 0x5, { /* slopeEast, slopeEast */
        [2] = {     0,      0, 0xdc5d, 0xdc5c, 0x1c05,      0,      0,      0},
        [3] = {0x1c5c, 0x1c5d,      0,      0,      0, 0x1c06,      0,      0},
        [4] = {     0,      0,      0,      0,      0,      0, 0x1c06, 0xdc53},
        [5] = {     0,      0,      0,      0,      0,      0,      0, 0x1c05},
    }},
    {0x05, 0x7, { /* slopeEast, slopeWest */
        [2] = {     0,      0, 0xdc5f, 0xdc5e,      0,      0,      0,      0},
        [3] = {0xdc61, 0xdc60,      0,      0,      0,      0,      0,      0},
    }},
    {0x05, 0xd, { /* slopeEast, slopeNorthAndEastOuter */
        [2] = {     0,      0,      0,      0, 0x1c58,      0,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0x1c06,      0,      0},
        [4] = {     0,      0,      0,      0,      0,      0, 0x1c06, 0xdc53},
        [5] = {     0,      0,      0,      0,      0,      0,      0, 0x1c05},
    }},
    {0x05, 0xb, { /* slopeEast, slopeSouthAndWestInner */
        [2] = {     0,      0, 0x1eee, 0x1eef,      0,      0,      0,      0},
        [3] = {0xdc61, 0xdc60,      0,      0,      0,      0,      0,      0},
    }},
    {0x05, 0x18, { /* slopeEast, slopeSoutheastFull */
        [2] = {     0,      0,      0,      0, 0x0cf5,      0,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0x0cf6,      0,      0},
        [4] = {     0,      0,      0,      0,      0,      0, 0x0cf6, 0x4ce8},
        [5] = {     0,      0,      0,      0,      0,      0,      0, 0x0cf5},
    }},
    {0x05, 0x19, { /* slopeEast, slopeNortheastFull */
        [2] = {     0,      0,      0,      0, 0x0cf5,      0,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0x0cf6,      0,      0},
        [4] = {     0,      0,      0,      0,      0,      0, 0x0cf6, 0xcce8},
        [5] = {     0,      0,      0,      0,      0,      0,      0, 0x0cf5},
    }},
    {0x05, -1, { /* slopeEast, wall */
        [2] = {     0,      0, 0xdc55, 0xdc54, 0xdcce,      0,      0,      0},
        [3] = {0xdc57, 0xdc56,      0,      0,      0, 0xdcd8,      0,      0},
        [4] = {     0,      0,      0,      0,      0,      0, 0x1c75, 0x1ccd},
        [5] = {     0,      0,      0,      0,      0,      0,      0, 0x1c74},
    }},
    {0x06, 0x0, { /* slopeNorth, nothing */
        [4] = {0x1cbc, 0xdc6c, 0xdc6f, 0xdc6e, 0x1c78, 0x1c79,      0,      0},
        [5] = {0x1cb4, 0x1c01, 0xdc6b, 0xdc6a, 0x1c6e, 0x1c6f, 0x1c7a, 0x1c7b},
    }},
    {0x06, 0x1, { /* slopeNorth, flat */
        [4] = {     0,      0,      0,      0, 0xdc4b, 0xdc4a,      0,      0},
        [5] = {     0,      0,      0,      0,      0,      0, 0xdc49, 0xdc48},
    }},
    {0x06, 0x6, { /* slopeNorth, slopeNorth */
        [4] = {     0,      0,      0,      0, 0x1c6e, 0x1c6f,      0,      0},
        [5] = {     0,      0,      0,      0,      0,      0, 0xdc6f, 0xdc6e},
    }},
    {0x06, 0x9, { /* slopeNorth, slopeNorthAndEastInner */
        [4] = {     0,      0,      0,      0, 0xdc73, 0xdc72,      0,      0},
        [5] = {     0,      0,      0,      0,      0,      0, 0xdc6f, 0xdc6e},
    }},
    {0x07, 0x0, { /* slopeWest, nothing */
        [4] = {     0,      0, 0x1c36, 0x1c37, 0x1c63, 0x1c62, 0x1c66, 0x1cbd},
        [5] = {0x1c38, 0x1c39, 0xdc62, 0xdc63, 0x1c64, 0x1c65, 0xdcca, 0x1cb5},
    }},
    {0x07, 0x1, { /* slopeWest, flat */
        [4] = {     0,      0, 0xdc3b, 0xdc3a,      0,      0,      0,      0},
        [5] = {0xdc41, 0xdc40,      0,      0,      0,      0,      0,      0},
    }},
    {0x07, 0x7, { /* slopeWest, slopeWest */
        [4] = {     0,      0, 0xdc62, 0xdc63,      0,      0,      0,      0},
        [5] = {0x1c63, 0x1c62,      0,      0,      0,      0,      0,      0},
    }},
    {0x07, 0xb, { /* slopeWest, slopeSouthAndWestInner */
        [4] = {     0,      0, 0xdc69, 0xdc68,      0,      0,      0,      0},
        [5] = {0x1c63, 0x1c62,      0,      0,      0,      0,      0,      0},
    }},
    {0x08, 0x0, { /* slopeSouthAndEastInner, nothing */
        [2] = {     0,      0, 0x1c7e, 0x1c7f, 0x1c93, 0x1c94,      0,      0},
        [3] = {0x1c80, 0x1c81, 0x1c06, 0xdc53, 0xdc2b, 0x1c0a, 0x1c95, 0x1c96},
        [4] = {0x1cc1, 0x1c52, 0xdc52, 0x1c05, 0x1c09, 0x1c2a, 0xdc2a, 0x1cc0},
        [5] = {0x1cb4, 0xdc75, 0xdc5d, 0xdc5c, 0xdc2d, 0xdc2c, 0x1c23, 0x1cb5},
        [6] = {     0,      0, 0x1cd8, 0xdc53, 0xdc2b, 0x1cd9,      0,      0},
        [7] = {     0,      0,      0, 0x1cce, 0x1cd0,      0,      0,      0},
    }},
    {0x09, 0x0, { /* slopeNorthAndEastInner, nothing */
        [2] = {     0,      0, 0x1c7e, 0x1c7f, 0x1c84,      0,      0,      0},
        [3] = {0x1c80, 0x1c81, 0x1c06, 0xdc53, 0x1c53, 0x1c85,      0,      0},
        [4] = {0x1cbe, 0xdc70, 0xdc59, 0xdc58, 0x1c5c, 0x1c5d, 0x1c85,      0},
        [5] = {0x1cb4, 0x1c01, 0xdc6b, 0xdc6a, 0xdc73, 0xdc72, 0xdc59, 0x1cb1},
    }},
    {0x0a, 0x0, { /* slopeNorthAndWestInner, nothing */
        [4] = {0x1cbc, 0xdc6c, 0xdc6f, 0xdc6e, 0x1c63, 0x1c62, 0x1c66, 0x1cbd},
        [5] = {0x1cb4, 0x1c01, 0xdc6b, 0xdc6a, 0x1c64, 0x1c65, 0x1cca, 0x1cb5},
    }},
    {0x0b, 0x0, { /* slopeSouthAndWestInner, nothing */
        [2] = {     0,      0,      0, 0x1c89, 0x1c93, 0x1c94,      0,      0},
        [3] = {     0,      0, 0x1c8a, 0x1c2b, 0xdc2b, 0x1c0a, 0x1c95, 0x1c96},
        [4] = {     0, 0x1c8a, 0x1c2c, 0x1c2d, 0xdc35, 0xdc34, 0x1c3e, 0x1cbf},
        [5] = {0x1cb0, 0xdc34, 0xdc69, 0xdc68, 0x1c64, 0x1c65, 0x1cca, 0x1cb5},
    }},
    {0x0c, 0x0, { /* slopeSouthAndEastOuter, nothing */
        [2] = {     0,      0,      0, 0x1c89, 0x1c84,      0,      0,      0},
        [3] = {     0,      0, 0x1c8a, 0x1c2b, 0x1c53, 0x1c85,      0,      0},
        [4] = {     0, 0x1c8a, 0x1c2c, 0x1c2d, 0x1c5c, 0x1c5d, 0x1c85,      0},
        [5] = {0x1c89, 0x1c2a, 0xdc2a, 0x1c09, 0x1c05, 0x1c52, 0xdc52, 0x1c84},
        [6] = {0x1cba, 0x1c2f, 0x1c0a, 0x1c2b, 0x1c53, 0x1c06, 0x1c56, 0x1cbb},
        [7] = {     0,      0, 0x1c30, 0x1c31, 0x1c54, 0x1c55,      0,      0},
    }},
    {0x0d, 0x0, { /* slopeNorthAndEastOuter, nothing */
        [4] = {0x1cc9, 0x1c59, 0x1c72, 0x1c73, 0x1c78, 0x1c79,      0,      0},
        [5] = {0x1cb4, 0xdc75, 0xdc5d, 0xdc5c, 0x1c58, 0x1c59, 0x1c3c, 0x1c3d},
        [6] = {     0,      0, 0x1cd8, 0xdc53, 0x1c53, 0x1c06, 0x1c56, 0x1cbb},
        [7] = {     0,      0,      0, 0x1cce, 0x1c54, 0x1c55,      0,      0},
    }},
    {0x0d, 0x1, { /* slopeNorthAndEastOuter, flat */
        [4] = {     0,      0,      0,      0, 0xdc4b, 0xdc4a,      0,      0},
        [5] = {     0,      0,      0,      0,      0,      0, 0x1c8d, 0x1c8e},
    }},
    {0x0d, 0x6, { /* slopeNorthAndEastOuter, slopeNorth */
        [4] = {     0,      0,      0,      0, 0x1c6e, 0x1c6f,      0,      0},
        [5] = {     0,      0,      0,      0,      0,      0, 0x1c72, 0x1c73},
    }},
    {0x0d, 0x9, { /* slopeNorthAndEastOuter, slopeNorthAndEastInner */
        [4] = {     0,      0,      0,      0, 0xdc73, 0xdc72,      0,      0},
        [5] = {     0,      0,      0,      0,      0,      0, 0x1c72, 0x1c73},
    }},
    {0x0e, 0x0, { /* slopeNorthAndWestOuter, nothing */
        [4] = {     0,      0, 0x1c36, 0x1c37, 0x1c78, 0x1c79,      0,      0},
        [5] = {0x1c38, 0x1c39, 0xdc62, 0xdc63, 0x1c6e, 0x1c6f, 0x1c7a, 0x1c7b},
    }},
    {0x0f, 0x0, { /* slopeSouthAndWestOuter, nothing */
        [4] = {     0,      0, 0x1c36, 0x1c37, 0x1c68, 0x1c69, 0x1c34, 0x1cb2},
        [5] = {0x1c32, 0x1c33, 0x1c34, 0x1c35, 0xdc2d, 0xdc2c, 0x1c23, 0x1cb5},
        [6] = {0x1cba, 0x1c2f, 0x1c0a, 0x1c2b, 0xdc2b, 0x1cd9,      0,      0},
        [7] = {     0,      0, 0x1c30, 0x1c31, 0x1cd0,      0,      0,      0},
    }},
    {0x0f, 0x1, { /* slopeSouthAndWestOuter, flat */
        [4] = {     0,      0, 0xdc3b, 0xdc3a,      0,      0,      0,      0},
        [5] = {0x1c8b, 0x1c8c,      0,      0,      0,      0,      0,      0},
    }},
    {0x0f, 0x7, { /* slopeSouthAndWestOuter, slopeWest */
        [4] = {     0,      0, 0xdc62, 0xdc63,      0,      0,      0,      0},
        [5] = {0x1c68, 0x1c69,      0,      0,      0,      0,      0,      0},
    }},
    {0x10, 0x0, { /* slopeSoutheastUpper, nothing */
        [2] = {     0,      0, 0x1c1e, 0x1c1f, 0x5c1f, 0x5c1e,      0,      0},
        [3] = {0x1c1c, 0x1c1d, 0x5c21, 0x5c20, 0x1c20, 0x1c21, 0x5c1d, 0x5c1c},
        [4] = {0x0a84, 0x8ce8, 0xcce8, 0x8cf3, 0xccf3, 0x8ce8, 0xcce8, 0x0a8b},
        [5] = {0x1cb4, 0x0a85, 0x8ce0, 0xcce8, 0x8ce8, 0xcce0, 0x0a8a, 0x1cb5},
        [6] = {     0,      0, 0x0a86, 0x4ce8, 0x0ce8, 0x0a89,      0,      0},
        [7] = {     0,      0,      0, 0x0a87, 0x0a88,      0,      0,      0},
    }},
    {0x11, 0x0, { /* slopeNortheastUpper, nothing */
        [2] = {     0,      0, 0x1c1e, 0x1c1f, 0x0cea,      0,      0,      0},
        [3] = {0x1c1c, 0x1c1d, 0x5c21, 0x5c20, 0x0ce8, 0xcceb,      0,      0},
        [4] = {0x1cb6, 0x1c1b, 0xdc21, 0xdc20, 0x0cf3, 0x0ce8, 0xcceb,      0},
        [5] = {0x1cb4, 0x1c01, 0x1c18, 0x1c19, 0x0ce8, 0xcce0, 0xcce8, 0x0cea},
    }},
    {0x12, 0x0, { /* slopeNorthwestUpper, nothing */
        [4] = {0x1e8c, 0x1e8d, 0x5cef, 0x5cee, 0x1cee, 0x1cef, 0x1e8e, 0x1e8f},
        [5] = {0x1cb4, 0x1c01, 0x1c18, 0x1c19, 0x1c14, 0x1c15, 0x1c02, 0x1cb5},
    }},
    {0x13, 0x0, { /* slopeSouthwestUpper, nothing */
        [2] = {     0,      0,      0, 0x0ce6, 0x5c1f, 0x5c1e,      0,      0},
        [3] = {     0,      0, 0x0ce4, 0x0ce5, 0x1c20, 0x1c21, 0x5c1d, 0x5c1c},
        [4] = {     0, 0x0ce4, 0x0ce5, 0x0ce2, 0x9c20, 0x9c21, 0x1c16, 0x1cb7},
        [5] = {0x0ce6, 0xcce5, 0x0ce1, 0x0ce5, 0x1c14, 0x1c15, 0x1c02, 0x1cb5},
    }},
    {0x14, 0x0, { /* slopeSoutheastLower, nothing */
        [2] = {     0,      0,      0, 0x4cea, 0x0cea,      0,      0,      0},
        [3] = {     0,      0, 0x88eb, 0xcce8, 0x8ce8, 0xcceb,      0,      0},
        [4] = {     0, 0x8ceb, 0xcce0, 0x4ce8, 0x0ce8, 0x4ce0, 0xcceb,      0},
        [5] = {0x4cea, 0x0ce8, 0x4ce8, 0x0cf3, 0x4cf3, 0x0ce8, 0x4ce8, 0x0cea},
        [6] = {0x1cb6, 0x1c1b, 0xdc21, 0xdc20, 0x9c20, 0x9c21, 0x1c16, 0x1cb7},
        [7] = {     0, 0x1c01, 0x1c18, 0x1c19, 0x1c14, 0x1c15, 0x1c02,      0},
    }},
    {0x15, 0x0, { /* slopeNortheastLower, nothing */
        [4] = {0x0a84, 0x0ce8, 0xcce0, 0xcce8, 0x5c1f, 0x5c1e,      0,      0},
        [5] = {0x1cb4, 0x0a85, 0xcce8, 0xccf3, 0x1c20, 0x1c21, 0x5c1d, 0x5c1c},
        [6] = {     0,      0, 0x0a86, 0xcce8, 0x9c20, 0x9c21, 0x1c16, 0x1cb7},
        [7] = {     0,      0,      0, 0x0a87, 0x1c14, 0x1c15, 0x1c02,      0},
    }},
    {0x16, 0x0, { /* slopeNorthwestLower, nothing */
        [4] = {     0,      0, 0x1c1e, 0x1c1f, 0x5c1f, 0x5c1e,      0,      0},
        [5] = {0x1c1c, 0x1c1d, 0x5c21, 0x5c20, 0x1c20, 0x1c21, 0x5c1d, 0x5c1c},
        [6] = {0x1cd6, 0xdccb, 0xdccd, 0x1c01, 0x1c02, 0x1cca, 0x1c5a, 0x1cd7},
        [7] = {0x1cb4, 0x1ccd, 0x1ccb, 0xdccb, 0x1c5a, 0xdc5a, 0xdcca, 0x1cb5},
    }},
    {0x17, 0x0, { /* slopeSouthwestLower, nothing */
        [4] = {     0,      0, 0x1c1e, 0x1c1f, 0xcce5, 0x0ce1, 0x0ce5, 0x0a83},
        [5] = {0x1c1c, 0x1c1d, 0x5c21, 0x5c20, 0x0ce2, 0xcce5, 0x0a82, 0x1cb5},
        [6] = {0x1cb6, 0x1c1b, 0xdc21, 0xdc20, 0xcce5, 0x0a81,      0,      0},
        [7] = {     0, 0x1c01, 0x1c18, 0x1c19, 0x0a80,      0,      0,      0},
    }},
    {0x18, 0x0, { /* slopeSoutheastFull, nothing */
        [0] = {     0,      0,      0, 0x4cea, 0x0cea,      0,      0,      0},
        [1] = {     0,      0, 0x88eb, 0xcce8, 0x8ce8, 0xcceb,      0,      0},
        [2] = {     0, 0x8ceb, 0xcce0, 0x4ce8, 0x0ce8, 0x4ce0, 0xcceb,      0},
        [3] = {0x4cea, 0x0ce8, 0x4ce8, 0x0cf3, 0x4cf3, 0x0ce8, 0x4ce8, 0x0cea},
        [4] = {0x0a84, 0x8ce8, 0xcce8, 0x8cf3, 0xccf3, 0x8ce8, 0xcce8, 0x0a8b},
        [5] = {0x1cb4, 0x0a85, 0x8ce0, 0xcce8, 0x8ce8, 0xcce0, 0x0a8a, 0x1cb5},
        [6] = {     0,      0, 0x0a86, 0x4ce8, 0x0ce8, 0x0a89,      0,      0},
        [7] = {     0,      0,      0, 0x0a87, 0x0a88,      0,      0,      0},
    }},
    {0x18, 0x18, { /* slopeSoutheastFull, slopeSoutheastFull */
        [0] = {     0,      0,      0, 0x0cf3, 0x0cf3,      0,      0,      0},
        [1] = {     0,      0, 0x0ce0,      0,      0, 0x0ce0,      0,      0},
        [2] = {     0, 0x0ce0,      0,      0,      0,      0, 0x0ce0,      0},
        [3] = {0x0cf3,      0,      0,      0,      0,      0,      0, 0x0cf3},
    }},
    {0x18, 0x1b, { /* slopeSoutheastFull, slopeSouthwestFull */
        [0] = {     0,      0,      0, 0xccf0,      0,      0,      0,      0},
        [1] = {     0,      0, 0xcce7,      0,      0,      0,      0,      0},
        [2] = {     0, 0xcce7,      0,      0,      0,      0,      0,      0},
        [3] = {0xccf0,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0x18, 0x4, { /* slopeSoutheastFull, slopeSouth */
        [0] = {     0,      0,      0, 0x0cf7,      0,      0,      0,      0},
        [1] = {     0,      0, 0x0cf8,      0,      0,      0,      0,      0},
        [2] = {     0, 0x0cf8,      0,      0,      0,      0,      0,      0},
        [3] = {0x0cf7,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0x18, 0x5, { /* slopeSoutheastFull, slopeEast */
        [0] = {     0,      0,      0,      0, 0xccf5,      0,      0,      0},
        [1] = {     0,      0,      0,      0,      0, 0xccf6,      0,      0},
        [2] = {     0,      0,      0,      0,      0,      0, 0xccf6,      0},
        [3] = {     0,      0,      0,      0,      0,      0,      0, 0xccf5},
    }},
    {0x18, 0x19, { /* slopeSoutheastFull, slopeNortheastFull */
        [0] = {     0,      0,      0,      0, 0x0cf3,      0,      0,      0},
        [1] = {     0,      0,      0,      0,      0, 0x0ce0,      0,      0},
        [2] = {     0,      0,      0,      0,      0,      0, 0x0ce0,      0},
        [3] = {     0,      0,      0,      0,      0,      0,      0, 0x0cf3},
    }},
    {0x19, 0x0, { /* slopeNortheastFull, nothing */
        [2] = {0x0a84, 0x0ce8, 0xcce0, 0xcce8, 0x0cea,      0,      0,      0},
        [3] = {0x1cb4, 0x0a85, 0xcce8, 0xccf3, 0x0ce8, 0xcceb,      0,      0},
        [4] = {0x1cd6, 0xdccb, 0x0a86, 0xcce8, 0x0cf3, 0x0ce8, 0xcceb,      0},
        [5] = {0x1cb4, 0x1ccd, 0x1ccb, 0x0a87, 0x0ce8, 0xcce0, 0xcce8, 0x0cea},
    }},
    {0x19, 0x19, { /* slopeNortheastFull, slopeNortheastFull */
        [2] = {     0,      0,      0,      0, 0x0cf3,      0,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0x0ce0,      0,      0},
        [4] = {     0,      0,      0,      0,      0,      0, 0x0ce0,      0},
        [5] = {     0,      0,      0,      0,      0,      0,      0, 0x0cf3},
    }},
    {0x19, 0x18, { /* slopeNortheastFull, slopeSoutheastFull */
        [2] = {     0,      0,      0,      0, 0x0cf3,      0,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0x0ce0,      0,      0},
        [4] = {     0,      0,      0,      0,      0,      0, 0x0ce0,      0},
        [5] = {     0,      0,      0,      0,      0,      0,      0, 0x0cf3},
    }},
    {0x19, 0x5, { /* slopeNortheastFull, slopeEast */
        [2] = {     0,      0,      0,      0, 0xccf5,      0,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0xccf6,      0,      0},
        [4] = {     0,      0,      0,      0,      0,      0, 0xccf6,      0},
        [5] = {     0,      0,      0,      0,      0,      0,      0, 0xccf5},
    }},
    {0x1a, 0x0, { /* slopeNorthwestFull, nothing */
        [4] = {0x1cd6, 0xdccb, 0xdccd, 0x1c01, 0x1c02, 0x1cca, 0x1c5a, 0x1cd7},
        [5] = {0x1cb4, 0x1ccd, 0x1ccb, 0xdccb, 0x1c5a, 0xdc5a, 0xdcca, 0x1cb5},
    }},
    {0x1b, 0x0, { /* slopeSouthwestFull, nothing */
        [2] = {     0,      0,      0, 0x0ce6, 0xcce5, 0x0ce1, 0x0ce5, 0x0a83},
        [3] = {     0,      0, 0x0ce4, 0x0ce5, 0x0ce2, 0xcce5, 0x0a82, 0x1cb5},
        [4] = {     0, 0x0ce4, 0x0ce5, 0x0ce2, 0xcce5, 0x0a81, 0x1c5a, 0x1cd7},
        [5] = {0x0ce6, 0xcce5, 0x0ce1, 0x0ce5, 0x0a80, 0xdc5a, 0xdcca, 0x1cb5},
    }},
    {0x1b, 0x1b, { /* slopeSouthwestFull, slopeSouthwestFull */
        [2] = {     0,      0,      0, 0x0ce2,      0,      0,      0,      0},
        [3] = {     0,      0, 0x0ce1,      0,      0,      0,      0,      0},
        [4] = {     0, 0x0ce1,      0,      0,      0,      0,      0,      0},
        [5] = {0x0ce2,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0x1b, 0x18, { /* slopeSouthwestFull, slopeSoutheastFull */
        [2] = {     0,      0,      0, 0x0cf0,      0,      0,      0,      0},
        [3] = {     0,      0, 0x0ce7,      0,      0,      0,      0,      0},
        [4] = {     0, 0x0ce7,      0,      0,      0,      0,      0,      0},
        [5] = {0x0cf0,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0x1b, 0x4, { /* slopeSouthwestFull, slopeSouth */
        [2] = {     0,      0,      0, 0x0cfb,      0,      0,      0,      0},
        [3] = {     0,      0, 0x0cfc,      0,      0,      0,      0,      0},
        [4] = {     0, 0x0cfc,      0,      0,      0,      0,      0,      0},
        [5] = {0x0cfb,      0,      0,      0,      0,      0,      0,      0},
    }},
    {0, 0, {{0}}}
};

static const Metatile obstacles[] = {
    {0x04, 0x0, { /* sand, nothing */
        [2] = {     0,      0, 0x15d8, 0x15d9, 0x15dc, 0x15dd,      0,      0},
        [3] = {0x15d8, 0x15d9, 0x15da, 0x15d7, 0x15d7, 0x15db, 0x15dc, 0x15dd},
        [4] = {0x167c, 0x167d, 0x15d6, 0x15d7, 0x15d7, 0x55d6, 0x167e, 0x167f},
        [5] = {     0, 0x566d, 0x15de, 0x15df, 0x15e0, 0x15e1, 0x166d,      0},
    }},
    {0x04, 0x4, { /* sand, sand */
        [2] = {     0,      0, 0x15d7, 0x15db, 0x15da, 0x15d7,      0,      0},
        [3] = {0x15d6, 0x15d7,      0,      0,      0,      0, 0x15d7, 0x55d6},
    }},
    {0x05, 0x0, { /* spikes, nothing */
        [2] = {     0,      0, 0x1ec2, 0x1ec3, 0x1ec4, 0x1ec5,      0,      0},
        [3] = {0x1ec0, 0x1ec1, 0x1ec8, 0x1ec9, 0x1eca, 0x1ecb, 0x1ec6, 0x1ec7},
        [4] = {0x1ecc, 0x1ecd, 0x1ed4, 0x1ed5, 0x1ed4, 0x1ed5, 0x1ece, 0x1ecf},
        [5] = {     0,      0, 0x1ed0, 0x1ed1, 0x1ed2, 0x1ed3,      0,      0},
    }},
    {0x05, 0x5, { /* spikes, spikes */
        [2] = {     0,      0, 0x1eca, 0x1ed6, 0x1edb, 0x1ec9,      0,      0},
        [3] = {0x1ed4, 0x1ed5, 0x1ed4, 0x1ed5, 0x1ed4, 0x1ed5, 0x1ed4, 0x1ed5},
        [4] = {0x1ed7, 0x1ed8,      0,      0,      0,      0, 0x1ed9, 0x1eda},
    }},
    {0x105, 0x0, { /* spikesEx, nothing */
        [2] = {     0,      0, 0x1ed4, 0x1ed5, 0x1ed4, 0x1ed5,      0,      0},
        [3] = {0x1ed4, 0x1ed5, 0x1ed4, 0x1ed5, 0x1ed4, 0x1ed5, 0x1ed4, 0x1ed5},
        [4] = {0x1ed7, 0x1ed8, 0x1ed4, 0x1ed5, 0x1ed4, 0x1ed5, 0x1ed9, 0x1eda},
        [5] = {     0,      0, 0x1ed0, 0x1ed1, 0x1ed2, 0x1ed3,      0,      0},
    }},
    {0x10, 0x0, { /* currentSouth, nothing */
        [2] = {     0,      0, 0x1a29, 0x1a3c, 0x1a42, 0x1a2c,      0,      0},
        [3] = {0x1a29, 0x1a3c, 0x1a2f, 0x1a3d, 0x1a3e, 0x1a41, 0x1a42, 0x1a2c},
        [4] = {0x1a31, 0x1a3f, 0x1a3e, 0x1a41, 0x1a2f, 0x1a3d, 0x1a40, 0x1a34},
        [5] = {     0,      0, 0x1a31, 0x1a3f, 0x1a40, 0x1a34,      0,      0},
    }},
    {0x10, 0x10, { /* currentSouth, currentSouth */
        [2] = {     0,      0, 0x1a3e, 0x1a41, 0x1a2f, 0x1a3d,      0,      0},
        [3] = {0x1a3e, 0x1a41,      0,      0,      0,      0, 0x1a2f, 0x1a3d},
    }},
    {0x10, 0x11, { /* currentSouth, currentEast */
        [2] = {     0,      0, 0x1a46, 0x1a41, 0x1a2f, 0x1a45,      0,      0},
        [3] = {0x1a46, 0x1a41,      0,      0,      0,      0, 0x1a2f, 0x1a45},
    }},
    {0x10, 0x12, { /* currentSouth, currentNorth */
        [2] = {     0,      0, 0x1a37, 0x1a41, 0x1a2f, 0x1a2f,      0,      0},
        [3] = {0x1a37, 0x1a41,      0,      0,      0,      0, 0x1a2f, 0x1a2f},
    }},
    {0x10, 0x13, { /* currentSouth, currentWest */
        [2] = {     0,      0, 0x1a2f, 0x1a41, 0x1a2f, 0x1a2e,      0,      0},
        [3] = {0x1a2f, 0x1a41,      0,      0,      0,      0, 0x1a2f, 0x1a2e},
    }},
    {0x11, 0x0, { /* currentEast, nothing */
        [2] = {     0,      0, 0x1a29, 0x1a43, 0x1a44, 0x1a2c,      0,      0},
        [3] = {0x1a29, 0x1a43, 0x1a47, 0x1a45, 0x1a46, 0x1a2f, 0x1a44, 0x1a2c},
        [4] = {0x1a31, 0x1a48, 0x1a46, 0x1a2f, 0x1a47, 0x1a45, 0x1a49, 0x1a34},
        [5] = {     0,      0, 0x1a31, 0x1a48, 0x1a49, 0x1a34,      0,      0},
    }},
    {0x11, 0x10, { /* currentEast, currentSouth */
        [2] = {     0,      0, 0x1a3e, 0x1a2f, 0x1a47, 0x1a3d,      0,      0},
        [3] = {0x1a3e, 0x1a2f,      0,      0,      0,      0, 0x1a47, 0x1a3d},
    }},
    {0x11, 0x11, { /* currentEast, currentEast */
        [2] = {     0,      0, 0x1a46, 0x1a2f, 0x1a47, 0x1a45,      0,      0},
        [3] = {0x1a46, 0x1a2f,      0,      0,      0,      0, 0x1a47, 0x1a45},
    }},
    {0x11, 0x12, { /* currentEast, currentNorth */
        [2] = {     0,      0, 0x1a37, 0x1a2f, 0x1a47, 0x1a2f,      0,      0},
        [3] = {0x1a37, 0x1a2f,      0,      0,      0,      0, 0x1a47, 0x1a2f},
    }},
    {0x11, 0x13, { /* currentEast, currentWest */
        [2] = {     0,      0, 0x1a2f, 0x1a2f, 0x1a47, 0x1a2e,      0,      0},
        [3] = {0x1a2f, 0x1a2f,      0,      0,      0,      0, 0x1a47, 0x1a2e},
    }},
    {0x12, 0x0, { /* currentNorth, nothing */
        [2] = {     0,      0, 0x1a29, 0x1a35, 0x1a36, 0x1a2c,      0,      0},
        [3] = {0x1a29, 0x1a35, 0x1a39, 0x1a2f, 0x1a37, 0x1a38, 0x1a36, 0x1a2c},
        [4] = {0x1a31, 0x1a3b, 0x1a37, 0x1a38, 0x1a39, 0x1a2f, 0x1a3a, 0x1a34},
        [5] = {     0,      0, 0x1a31, 0x1a3b, 0x1a3a, 0x1a34,      0,      0},
    }},
    {0x12, 0x10, { /* currentNorth, currentSouth */
        [2] = {     0,      0, 0x1a3e, 0x1a38, 0x1a39, 0x1a3d,      0,      0},
        [3] = {0x1a3e, 0x1a38,      0,      0,      0,      0, 0x1a39, 0x1a3d},
    }},
    {0x12, 0x11, { /* currentNorth, currentEast */
        [2] = {     0,      0, 0x1a46, 0x1a38, 0x1a39, 0x1a45,      0,      0},
        [3] = {0x1a46, 0x1a38,      0,      0,      0,      0, 0x1a39, 0x1a45},
    }},
    {0x12, 0x12, { /* currentNorth, currentNorth */
        [2] = {     0,      0, 0x1a37, 0x1a38, 0x1a39, 0x1a2f,      0,      0},
        [3] = {0x1a37, 0x1a38,      0,      0,      0,      0, 0x1a39, 0x1a2f},
    }},
    {0x12, 0x13, { /* currentNorth, currentWest */
        [2] = {     0,      0, 0x1a2f, 0x1a38, 0x1a39, 0x1a2e,      0,      0},
        [3] = {0x1a2f, 0x1a38,      0,      0,      0,      0, 0x1a39, 0x1a2e},
    }},
    {0x13, 0x0, { /* currentWest, nothing */
        [2] = {     0,      0, 0x1a29, 0x1a2a, 0x1a2b, 0x1a2c,      0,      0},
        [3] = {0x1a29, 0x1a2a, 0x1a2d, 0x1a2e, 0x1a2f, 0x1a30, 0x1a2b, 0x1a2c},
        [4] = {0x1a31, 0x1a32, 0x1a2f, 0x1a30, 0x1a2d, 0x1a2e, 0x1a33, 0x1a34},
        [5] = {     0,      0, 0x1a31, 0x1a32, 0x1a33, 0x1a34,      0,      0},
    }},
    {0x13, 0x10, { /* currentWest, currentSouth */
        [2] = {     0,      0, 0x1a3e, 0x1a30, 0x1a2d, 0x1a3d,      0,      0},
        [3] = {0x1a3e, 0x1a30,      0,      0,      0,      0, 0x1a2d, 0x1a3d},
    }},
    {0x13, 0x11, { /* currentWest, currentEast */
        [2] = {     0,      0, 0x1a46, 0x1a30, 0x1a2d, 0x1a45,      0,      0},
        [3] = {0x1a46, 0x1a30,      0,      0,      0,      0, 0x1a2d, 0x1a45},
    }},
    {0x13, 0x12, { /* currentWest, currentNorth */
        [2] = {     0,      0, 0x1a37, 0x1a30, 0x1a2d, 0x1a2f,      0,      0},
        [3] = {0x1a37, 0x1a30,      0,      0,      0,      0, 0x1a2d, 0x1a2f},
    }},
    {0x13, 0x13, { /* currentWest, currentWest */
        [2] = {     0,      0, 0x1a2f, 0x1a30, 0x1a2d, 0x1a2e,      0,      0},
        [3] = {0x1a2f, 0x1a30,      0,      0,      0,      0, 0x1a2d, 0x1a2e},
    }},
    {0x14, 0x0, { /* arrowSouth, nothing */
        [3] = {     0,      0, 0x99d1, 0x99d2, 0x99d3, 0x99d4,      0,      0},
        [4] = {     0,      0, 0x99cd, 0x99ce, 0x99cf, 0x99d0,      0,      0},
    }},
    {0x15, 0x0, { /* arrowEast, nothing */
        [3] = {     0,      0, 0xd9d4, 0xd9d3, 0xd9d2, 0xd9d1,      0,      0},
        [4] = {     0,      0, 0xd9d0, 0xd9cf, 0xd9ce, 0xd9cd,      0,      0},
    }},
    {0x16, 0x0, { /* arrowNorth, nothing */
        [3] = {     0,      0, 0x59d0, 0x59cf, 0x59ce, 0x59cd,      0,      0},
        [4] = {     0,      0, 0x59d4, 0x59d3, 0x59d2, 0x59d1,      0,      0},
    }},
    {0x17, 0x0, { /* arrowWest, nothing */
        [3] = {     0,      0, 0x19cd, 0x19ce, 0x19cf, 0x19d0,      0,      0},
        [4] = {     0,      0, 0x19d1, 0x19d2, 0x19d3, 0x19d4,      0,      0},
    }},
    {0x18, 0x0, { /* boosterSouth, nothing */
        [2] = {     0,      0,      0, 0xdaaf, 0xdaae,      0,      0,      0},
        [3] = {     0, 0xdaad, 0xdaac, 0xdaab, 0xdaaa, 0xdaa9, 0xdaa8,      0},
        [4] = {     0, 0xdaa7, 0xdaa6, 0xdaa5, 0xdaa4, 0xdaa3, 0xdaa2,      0},
        [5] = {     0,      0,      0, 0xdaa1, 0xdaa0,      0,      0,      0},
    }},
    {0x19, 0x0, { /* boosterEast, nothing */
        [2] = {     0,      0,      0, 0x9aae, 0x9aaf,      0,      0,      0},
        [3] = {     0, 0x9aa8, 0x9aa9, 0x9aaa, 0x9aab, 0x9aac, 0x9aad,      0},
        [4] = {     0, 0x9aa2, 0x9aa3, 0x9aa4, 0x9aa5, 0x9aa6, 0x9aa7,      0},
        [5] = {     0,      0,      0, 0x9aa0, 0x9aa1,      0,      0,      0},
    }},
    {0x1a, 0x0, { /* boosterNorth, nothing */
        [2] = {     0,      0,      0, 0x1aa0, 0x1aa1,      0,      0,      0},
        [3] = {     0, 0x1aa2, 0x1aa3, 0x1aa4, 0x1aa5, 0x1aa6, 0x1aa7,      0},
        [4] = {     0, 0x1aa8, 0x1aa9, 0x1aaa, 0x1aab, 0x1aac, 0x1aad,      0},
        [5] = {     0,      0,      0, 0x1aae, 0x1aaf,      0,      0,      0},
    }},
    {0x1b, 0x0, { /* boosterWest, nothing */
        [2] = {     0,      0,      0, 0x5aa1, 0x5aa0,      0,      0,      0},
        [3] = {     0, 0x5aa7, 0x5aa6, 0x5aa5, 0x5aa4, 0x5aa3, 0x5aa2,      0},
        [4] = {     0, 0x5aad, 0x5aac, 0x5aab, 0x5aaa, 0x5aa9, 0x5aa8,      0},
        [5] = {     0,      0,      0, 0x5aaf, 0x5aae,      0,      0,      0},
    }},
    {0x1c, 0x0, { /* ventNorthSouth, nothing */
        [2] = {     0,      0,      0,      0,      0, 0x5a62,      0,      0},
        [3] = {     0,      0,      0, 0x5a66, 0x5a65, 0x5a64, 0x5a63,      0},
        [4] = {     0, 0x5a69, 0x5a65, 0x5a68, 0x5a67,      0,      0,      0},
        [5] = {     0, 0x5a6b, 0x5a6a,      0,      0,      0,      0,      0},
    }},
    {0x1c, 0x1c, { /* ventNorthSouth, ventNorthSouth */
        [2] = {     0,      0,      0,      0,      0, 0x5a66,      0,      0},
        [3] = {     0,      0,      0, 0x5a66, 0x5a65, 0x5a68, 0x5a67,      0},
        [4] = {     0, 0x5a69, 0x5a65, 0x5a68, 0x5a67,      0,      0,      0},
        [5] = {     0, 0x5a6b, 0x5a6a,      0,      0,      0,      0,      0},
    }},
    {0x1d, 0x0, { /* ventEastWest, nothing */
        [2] = {     0,      0, 0x1a62,      0,      0,      0,      0,      0},
        [3] = {     0, 0x1a63, 0x1a64, 0x1a65, 0x1a66,      0,      0,      0},
        [4] = {     0,      0,      0, 0x1a67, 0x1a68, 0x1a65, 0x1a69,      0},
        [5] = {     0,      0,      0,      0,      0, 0x1a6a, 0x1a6b,      0},
    }},
    {0x1d, 0x1d, { /* ventEastWest, ventEastWest */
        [2] = {     0,      0, 0x1a66,      0,      0,      0,      0,      0},
        [3] = {     0, 0x1a67, 0x1a68, 0x1a65, 0x1a66,      0,      0,      0},
        [4] = {     0,      0,      0, 0x1a67, 0x1a68, 0x1a65, 0x1a69,      0},
        [5] = {     0,      0,      0,      0,      0, 0x1a6a, 0x1a6b,      0},
    }},
    {0x20, 0x0, { /* bounceSouth, nothing */
        [2] = {     0,      0,      0, 0x15e4, 0x15e5, 0x15e6,      0,      0},
        [3] = {     0,      0, 0x15ea, 0x15eb, 0x15ec, 0x15ed, 0x15ee, 0x15ef},
        [4] = {     0, 0x15ea, 0x15f1, 0x15f2, 0x15f3, 0x15f4, 0x15f5, 0x15f6},
        [5] = {0xd5f6, 0xd5f5, 0xd5f4, 0xd5f3, 0xd5f2, 0xd5f1, 0xd5ea,      0},
        [6] = {0xd5ef, 0xd5ee, 0xd5ed, 0xd5ec, 0xd5eb, 0xd5ea,      0,      0},
        [7] = {     0,      0, 0xd5e6, 0xd5e5, 0xd5e4,      0,      0,      0},
    }},
    {0x20, 0x20, { /* bounceSouth, bounceSouth */
        [2] = {     0,      0, 0xd5f4, 0x15f3, 0xd5f2, 0xd608, 0x1405,      0},
        [3] = {     0, 0xd608, 0x1405, 0xd5ec,      0, 0x1405, 0x1608, 0x15f2},
        [4] = {0x15ec, 0x1405, 0x1608,      0,      0,      0,      0,      0},
        [5] = {0x15f3, 0x15f4,      0,      0,      0,      0,      0,      0},
    }},
    {0x21, 0x0, { /* bounceEast, nothing */
        [2] = {     0,      0, 0x55e6, 0x55e5, 0x55e4,      0,      0,      0},
        [3] = {0x55ef, 0x55ee, 0x55ed, 0x55ec, 0x55eb, 0x55ea,      0,      0},
        [4] = {0x55f6, 0x55f5, 0x55f4, 0x55f3, 0x55f2, 0x55f1, 0x55ea,      0},
        [5] = {     0, 0x95ea, 0x95f1, 0x95f2, 0x95f3, 0x95f4, 0x95f5, 0x95f6},
        [6] = {     0,      0, 0x95ea, 0x95eb, 0x95ec, 0x95ed, 0x95ee, 0x95ef},
        [7] = {     0,      0,      0, 0x95e4, 0x95e5, 0x95e6,      0,      0},
    }},
    {0x21, 0x21, { /* bounceEast, bounceEast */
        [2] = {     0, 0x5405, 0x9608, 0x95f2, 0x55f3, 0x95f4,      0,      0},
        [3] = {0x55f2, 0x5608, 0x5405,      0, 0x95ec, 0x5405, 0x9608,      0},
        [4] = {     0,      0,      0,      0,      0, 0x5608, 0x5405, 0x55ec},
        [5] = {     0,      0,      0,      0,      0,      0, 0x55f4, 0x55f3},
    }},
    {0x22, 0x0, { /* bounceNorth, nothing */
        [4] = {0x55fc, 0x55fb, 0x55fa, 0x55f9, 0x55f8, 0x55f7,      0,      0},
        [5] = {     0,      0, 0x95f7, 0x95f8, 0x95f9, 0x95fa, 0x95fb, 0x95fc},
    }},
    {0x22, 0x22, { /* bounceNorth, bounceNorth */
        [3] = {0x5604, 0x9605, 0x5602, 0x5601,      0,      0,      0,      0},
        [4] = {0x9601, 0x9602, 0x9603, 0x9604, 0x55ff, 0x55fe, 0x55fd,      0},
        [5] = {     0,      0,      0,      0,      0,      0, 0x95fe, 0x95ff},
    }},
    {0x122, 0x0, { /* bounceNorthEx, nothing */
        [3] = {0x5604, 0x9605, 0x5605, 0x9604,      0,      0,      0,      0},
        [4] = {0x9601, 0x9602, 0x9603, 0x9604, 0x55f8, 0x55f7,      0,      0},
        [5] = {     0,      0, 0x95f7, 0x95f8, 0x95f9, 0x95fa, 0x95fe, 0x95ff},
    }},
    {0x122, 0x22, { /* bounceNorthEx, bounceNorth */
        [4] = {     0,      0,      0,      0, 0x5604, 0x9605, 0x5605,      0},
    }},
    {0x23, 0x0, { /* bounceWest, nothing */
        [4] = {     0,      0, 0x15f7, 0x15f8, 0x15f9, 0x15fa, 0x15fb, 0x15fc},
        [5] = {0xd5fc, 0xd5fb, 0xd5fa, 0xd5f9, 0xd5f8, 0xd5f7,      0,      0},
    }},
    {0x23, 0x23, { /* bounceWest, bounceWest */
        [3] = {     0,      0,      0,      0, 0x1601, 0x1602, 0xd605, 0x1604},
        [4] = {     0, 0x15fd, 0x15fe, 0x15ff, 0xd604, 0xd603, 0xd602, 0xd601},
        [5] = {0xd5ff, 0xd5fe,      0,      0,      0,      0,      0,      0},
    }},
    {0x123, 0x0, { /* bounceWestEx, nothing */
        [3] = {     0,      0,      0,      0, 0xd604, 0x1605, 0xd605, 0x1604},
        [4] = {     0,      0, 0x15f7, 0x15f8, 0xd604, 0xd603, 0xd602, 0xd601},
        [5] = {0xd5ff, 0xd5fe, 0xd5fa, 0xd5f9, 0xd5f8, 0xd5f7,      0,      0},
    }},
    {0x123, 0x23, { /* bounceWestEx, bounceWest */
        [4] = {     0, 0x1605, 0xd605, 0x1604,      0,      0,      0,      0},
    }},
    {0x24, 0x0, { /* bounceFlat, nothing */
        [2] = {     0,      0, 0x15e2, 0x15e3, 0x55e3, 0x55e2,      0,      0},
        [3] = {0x15e7, 0x15e8, 0x15e9, 0x1607, 0x5607, 0x55e9, 0x55e8, 0x55e7},
        [4] = {0x95e7, 0x95e8, 0x95e9, 0x9607, 0xd607, 0xd5e9, 0xd5e8, 0xd5e7},
        [5] = {     0,      0, 0x95e2, 0x95e3, 0xd5e3, 0xd5e2,      0,      0},
    }},
    {0x24, 0x24, { /* bounceFlat, bounceFlat */
        [2] = {     0, 0xd606, 0x9606, 0x9607, 0xd607, 0xd606, 0x9606,      0},
        [3] = {0x5607, 0x5606, 0x1606,      0,      0, 0x5606, 0x1606, 0x1607},
    }},
    {0x28, 0x0, { /* bumperNorthSouth, nothing */
        [2] = {     0,      0,      0,      0,      0, 0x5e79,      0,      0},
        [3] = {     0,      0,      0, 0x5e79, 0x5e78, 0x5e77, 0x5e75,      0},
        [4] = {     0, 0x5e79, 0x5e78, 0x5e77, 0x5e7a,      0,      0,      0},
        [5] = {     0,      0, 0x5e7a,      0,      0,      0,      0,      0},
    }},
    {0x28, 0x28, { /* bumperNorthSouth, bumperNorthSouth */
        [2] = {     0,      0,      0,      0,      0, 0x5e79, 0x5e78, 0x5e77},
        [3] = {     0,      0,      0, 0x5e79, 0x5e78, 0x5e77, 0x5e7a,      0},
        [4] = {     0, 0x5e79, 0x5e78, 0x5e77, 0x5e7a,      0,      0,      0},
        [5] = {     0,      0, 0x5e7a,      0,      0,      0,      0,      0},
    }},
    {0x28, 0x2a, { /* bumperNorthSouth, bumperSouthWest */
        [2] = {     0,      0,      0,      0,      0, 0x1e72, 0x5e72,      0},
        [3] = {     0,      0,      0, 0x5e79, 0x5e78, 0x5e77, 0x5e75,      0},
        [4] = {     0, 0x5e79, 0x5e78, 0x5e77, 0x5e7a,      0,      0,      0},
        [5] = {     0,      0, 0x5e7a,      0,      0,      0,      0,      0},
    }},
    {0x28, 0x2d, { /* bumperNorthSouth, bumperSouthEast */
        [2] = {     0,      0,      0,      0,      0, 0x5e79, 0x1e70,      0},
        [3] = {     0,      0,      0, 0x5e79, 0x5e78, 0x5e77, 0x1e71,      0},
        [4] = {     0, 0x5e79, 0x5e78, 0x5e77, 0x5e7a,      0,      0,      0},
        [5] = {     0,      0, 0x5e7a,      0,      0,      0,      0,      0},
    }},
    {0x29, 0x0, { /* bumperEastWest, nothing */
        [2] = {     0,      0, 0x1e79,      0,      0,      0,      0,      0},
        [3] = {     0, 0x1e75, 0x1e77, 0x1e78, 0x1e79,      0,      0,      0},
        [4] = {     0,      0,      0, 0x1e7a, 0x1e77, 0x1e78, 0x1e79,      0},
        [5] = {     0,      0,      0,      0,      0, 0x1e7a,      0,      0},
    }},
    {0x29, 0x29, { /* bumperEastWest, bumperEastWest */
        [2] = {0x1e77, 0x1e78, 0x1e79,      0,      0,      0,      0,      0},
        [3] = {     0, 0x1e7a, 0x1e77, 0x1e78, 0x1e79,      0,      0,      0},
        [4] = {     0,      0,      0, 0x1e7a, 0x1e77, 0x1e78, 0x1e79,      0},
        [5] = {     0,      0,      0,      0,      0, 0x1e7a,      0,      0},
    }},
    {0x29, 0x2c, { /* bumperEastWest, bumperNorthEast */
        [2] = {     0, 0x1e72, 0x5e72,      0,      0,      0,      0,      0},
        [3] = {     0, 0x1e75, 0x1e77, 0x1e78, 0x1e79,      0,      0,      0},
        [4] = {     0,      0,      0, 0x1e7a, 0x1e77, 0x1e78, 0x1e79,      0},
        [5] = {     0,      0,      0,      0,      0, 0x1e7a,      0,      0},
    }},
    {0x29, 0x2d, { /* bumperEastWest, bumperSouthEast */
        [2] = {     0, 0x1e70, 0x1e79,      0,      0,      0,      0,      0},
        [3] = {     0, 0x1e71, 0x1e77, 0x1e78, 0x1e79,      0,      0,      0},
        [4] = {     0,      0,      0, 0x1e7a, 0x1e77, 0x1e78, 0x1e79,      0},
        [5] = {     0,      0,      0,      0,      0, 0x1e7a,      0,      0},
    }},
    {0x2c, 0x0, { /* bumperNorthEast, nothing */
        [2] = {     0,      0,      0,      0,      0, 0x1e74, 0x5e74,      0},
        [3] = {     0,      0,      0,      0,      0, 0x1e72, 0x5e72,      0},
        [4] = {     0,      0,      0,      0,      0, 0x1e72, 0x5e72,      0},
        [5] = {     0,      0,      0,      0,      0, 0x1e75, 0x5e75,      0},
    }},
    {0x2c, 0x28, { /* bumperNorthEast, bumperNorthSouth */
        [2] = {     0,      0,      0,      0,      0, 0x1e74, 0x5e78,      0},
        [3] = {     0,      0,      0,      0,      0, 0x1e72, 0x5e76,      0},
        [4] = {     0,      0,      0,      0,      0, 0x1e72, 0x5e72,      0},
        [5] = {     0,      0,      0,      0,      0, 0x1e75, 0x5e75,      0},
    }},
    {0x2c, 0x2d, { /* bumperNorthEast, bumperSouthEast */
        [2] = {     0,      0,      0,      0,      0,      0, 0x1e70,      0},
        [3] = {     0,      0,      0,      0,      0, 0x1e72, 0x1e6f,      0},
        [4] = {     0,      0,      0,      0,      0, 0x1e72, 0x5e72,      0},
        [5] = {     0,      0,      0,      0,      0, 0x1e75, 0x5e75,      0},
    }},
    {0x2c, 0x2a, { /* bumperNorthEast, bumperSouthWest */
        [2] = {     0,      0,      0,      0,      0, 0x1e72, 0x5e72,      0},
        [3] = {     0,      0,      0,      0,      0, 0x1e72, 0x5e72,      0},
        [4] = {     0,      0,      0,      0,      0, 0x1e72, 0x5e72,      0},
        [5] = {     0,      0,      0,      0,      0, 0x1e75, 0x5e75,      0},
    }},
    {0x2d, 0x0, { /* bumperSouthEast, nothing */
        [4] = {     0,      0, 0x1e70, 0x1e70, 0x1e70, 0x1e70,      0,      0},
        [5] = {     0,      0, 0x1e71, 0x1e71, 0x1e71, 0x1e71,      0,      0},
    }},
    {0x2a, 0x0, { /* bumperSouthWest, nothing */
        [2] = {     0, 0x1e74, 0x5e74,      0,      0,      0,      0,      0},
        [3] = {     0, 0x1e72, 0x5e72,      0,      0,      0,      0,      0},
        [4] = {     0, 0x1e72, 0x5e72,      0,      0,      0,      0,      0},
        [5] = {     0, 0x1e75, 0x5e75,      0,      0,      0,      0,      0},
    }},
    {0x2a, 0x29, { /* bumperSouthWest, bumperEastWest */
        [2] = {     0, 0x1e78, 0x5e74,      0,      0,      0,      0,      0},
        [3] = {     0, 0x1e76, 0x5e72,      0,      0,      0,      0,      0},
        [4] = {     0, 0x1e72, 0x5e72,      0,      0,      0,      0,      0},
        [5] = {     0, 0x1e75, 0x5e75,      0,      0,      0,      0,      0},
    }},
    {0x2a, 0x2c, { /* bumperSouthWest, bumperNorthEast */
        [2] = {     0, 0x1e72, 0x5e72,      0,      0,      0,      0,      0},
        [3] = {     0, 0x1e72, 0x5e72,      0,      0,      0,      0,      0},
        [4] = {     0, 0x1e72, 0x5e72,      0,      0,      0,      0,      0},
        [5] = {     0, 0x1e75, 0x5e75,      0,      0,      0,      0,      0},
    }},
    {0x2a, 0x2d, { /* bumperSouthWest, bumperSouthEast */
        [2] = {     0, 0x1e70,      0,      0,      0,      0,      0,      0},
        [3] = {     0, 0x5e6f, 0x5e72,      0,      0,      0,      0,      0},
        [4] = {     0, 0x1e72, 0x5e72,      0,      0,      0,      0,      0},
        [5] = {     0, 0x1e75, 0x5e75,      0,      0,      0,      0,      0},
    }},
    {0x2b, 0x0, { /* bumperNorthWest, nothing */
        [2] = {     0,      0, 0x1e70, 0x1e70, 0x1e70, 0x1e70,      0,      0},
        [3] = {     0,      0, 0x1e71, 0x1e71, 0x1e71, 0x1e71,      0,      0},
    }},
    {0x2b, 0x2c, { /* bumperNorthWest, bumperNorthEast */
        [2] = {     0,      0, 0x1e6e, 0x1e70, 0x1e70, 0x1e70,      0,      0},
        [3] = {     0,      0, 0x1e71, 0x1e71, 0x1e71, 0x1e71,      0,      0},
    }},
    {0x2b, 0x2a, { /* bumperNorthWest, bumperSouthWest */
        [2] = {     0,      0, 0x1e70, 0x1e70, 0x1e70, 0x5e6e,      0,      0},
        [3] = {     0,      0, 0x1e71, 0x1e71, 0x1e71, 0x1e71,      0,      0},
    }},
    {0x30, 0x0, { /* beltSouth, nothing */
        [2] = {     0,      0,      0,      0, 0x5182, 0x5181,      0,      0},
        [3] = {     0,      0, 0x5182, 0x5186, 0x5185, 0x5184, 0x5183,      0},
        [4] = {     0, 0x5189, 0x5185, 0x5184, 0x5188, 0x5187,      0,      0},
        [5] = {     0,      0, 0x518a, 0x5187,      0,      0,      0,      0},
    }},
    {0x30, 0x30, { /* beltSouth, beltSouth */
        [2] = {     0,      0,      0,      0,      0, 0x5186,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x5188,      0},
    }},
    {0x30, 0x38, { /* beltSouth, beltSouthUp */
        [2] = {     0,      0,      0,      0,      0, 0x519c,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x51a1,      0},
    }},
    {0x30, 0x35, { /* beltSouth, beltSouthDown */
        [2] = {     0,      0,      0,      0,      0, 0x519e,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x51a3,      0},
    }},
    {0x31, 0x0, { /* beltEast, nothing */
        [2] = {     0,      0, 0x1181, 0x1182,      0,      0,      0,      0},
        [3] = {     0, 0x1183, 0x1184, 0x1185, 0x1186, 0x1182,      0,      0},
        [4] = {     0,      0, 0x1187, 0x1188, 0x1184, 0x1185, 0x1189,      0},
        [5] = {     0,      0,      0,      0, 0x1187, 0x118a,      0,      0},
    }},
    {0x31, 0x31, { /* beltEast, beltEast */
        [2] = {     0,      0, 0x1186,      0,      0,      0,      0,      0},
        [3] = {     0, 0x1188,      0,      0,      0,      0,      0,      0},
    }},
    {0x31, 0x3a, { /* beltEast, beltEastUp */
        [2] = {     0,      0, 0x119c,      0,      0,      0,      0,      0},
        [3] = {     0, 0x11a1,      0,      0,      0,      0,      0,      0},
    }},
    {0x31, 0x37, { /* beltEast, beltEastDown */
        [2] = {     0,      0, 0x119e,      0,      0,      0,      0,      0},
        [3] = {     0, 0x11a3,      0,      0,      0,      0,      0,      0},
    }},
    {0x32, 0x0, { /* beltNorth, nothing */
        [2] = {     0,      0,      0,      0, 0x51a6, 0x51a5,      0,      0},
        [3] = {     0,      0, 0x51a6, 0x51aa, 0x51a9, 0x51a8, 0x51a7,      0},
        [4] = {     0, 0x51ad, 0x51a9, 0x51a8, 0x51ac, 0x51ab,      0,      0},
        [5] = {     0,      0, 0x51ae, 0x51ab,      0,      0,      0,      0},
    }},
    {0x32, 0x32, { /* beltNorth, beltNorth */
        [2] = {     0,      0,      0,      0,      0, 0x51aa,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x51ac,      0},
    }},
    {0x32, 0x34, { /* beltNorth, beltNorthUp */
        [2] = {     0,      0,      0,      0,      0, 0x51c1,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x51c6,      0},
    }},
    {0x32, 0x39, { /* beltNorth, beltNorthDown */
        [2] = {     0,      0,      0,      0,      0, 0x51bf,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x51c4,      0},
    }},
    {0x33, 0x0, { /* beltWest, nothing */
        [2] = {     0,      0, 0x11a5, 0x11a6,      0,      0,      0,      0},
        [3] = {     0, 0x11a7, 0x11a8, 0x11a9, 0x11aa, 0x11a6,      0,      0},
        [4] = {     0,      0, 0x11ab, 0x11ac, 0x11a8, 0x11a9, 0x11ad,      0},
        [5] = {     0,      0,      0,      0, 0x11ab, 0x11ae,      0,      0},
    }},
    {0x33, 0x33, { /* beltWest, beltWest */
        [2] = {     0,      0, 0x11aa,      0,      0,      0,      0,      0},
        [3] = {     0, 0x11ac,      0,      0,      0,      0,      0,      0},
    }},
    {0x33, 0x36, { /* beltWest, beltWestUp */
        [2] = {     0,      0, 0x11c1,      0,      0,      0,      0,      0},
        [3] = {     0, 0x11c6,      0,      0,      0,      0,      0,      0},
    }},
    {0x33, 0x3b, { /* beltWest, beltWestDown */
        [2] = {     0,      0, 0x11bf,      0,      0,      0,      0,      0},
        [3] = {     0, 0x11c4,      0,      0,      0,      0,      0,      0},
    }},
    {0x38, 0x0, { /* beltSouthUp, nothing */
        [4] = {     0, 0x518f, 0x518e, 0x518e, 0x518e, 0x518d,      0,      0},
        [5] = {     0,      0, 0x5196, 0x5195, 0x5195, 0x5194, 0x5193,      0},
    }},
    {0x38, 0x38, { /* beltSouthUp, beltSouthUp */
        [4] = {     0,      0,      0,      0,      0, 0x518e,      0,      0},
        [5] = {     0,      0,      0,      0,      0, 0x5195, 0x5195,      0},
    }},
    {0x38, 0x30, { /* beltSouthUp, beltSouth */
        [4] = {     0,      0,      0,      0,      0, 0x519d,      0,      0},
        [5] = {     0,      0,      0,      0,      0, 0x5195, 0x51a2,      0},
    }},
    {0x35, 0x0, { /* beltSouthDown, nothing */
        [2] = {     0,      0,      0,      0, 0x518c, 0x518b,      0,      0},
        [3] = {     0,      0,      0, 0x518c, 0x5192, 0x5191, 0x5190,      0},
        [4] = {     0,      0, 0x518c, 0x5192, 0x5191, 0x5198, 0x5197,      0},
        [5] = {     0, 0x518c, 0x5192, 0x5191, 0x5198, 0x5197,      0,      0},
        [6] = {     0, 0x5199, 0x5191, 0x5198, 0x5197,      0,      0,      0},
        [7] = {     0,      0, 0x519a, 0x5197,      0,      0,      0,      0},
    }},
    {0x35, 0x35, { /* beltSouthDown, beltSouthDown */
        [2] = {     0,      0,      0,      0,      0, 0x5192,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x5198,      0},
    }},
    {0x35, 0x38, { /* beltSouthDown, beltSouthUp */
        [2] = {     0,      0,      0,      0,      0, 0x519f,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x51a4,      0},
    }},
    {0x35, 0x30, { /* beltSouthDown, beltSouth */
        [2] = {     0,      0,      0,      0,      0, 0x519b,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x51a0,      0},
    }},
    {0x3a, 0x0, { /* beltEastUp, nothing */
        [4] = {     0,      0, 0x118d, 0x118e, 0x118e, 0x118e, 0x118f,      0},
        [5] = {     0, 0x1193, 0x1194, 0x1195, 0x1195, 0x1196,      0,      0},
    }},
    {0x3a, 0x3a, { /* beltEastUp, beltEastUp */
        [4] = {     0,      0, 0x118e,      0,      0,      0,      0,      0},
        [5] = {     0, 0x1194, 0x1195,      0,      0,      0,      0,      0},
    }},
    {0x3a, 0x31, { /* beltEastUp, beltEast */
        [4] = {     0,      0, 0x119d,      0,      0,      0,      0,      0},
        [5] = {     0, 0x11a2, 0x1195,      0,      0,      0,      0,      0},
    }},
    {0x37, 0x0, { /* beltEastDown, nothing */
        [2] = {     0,      0, 0x118b, 0x118c,      0,      0,      0,      0},
        [3] = {     0, 0x1190, 0x1191, 0x1192, 0x118c,      0,      0,      0},
        [4] = {     0, 0x1197, 0x1198, 0x1191, 0x1192, 0x118c,      0,      0},
        [5] = {     0,      0, 0x1197, 0x1198, 0x1191, 0x1192, 0x118c,      0},
        [6] = {     0,      0,      0, 0x1197, 0x1198, 0x1191, 0x1199,      0},
        [7] = {     0,      0,      0,      0, 0x1197, 0x119a,      0,      0},
    }},
    {0x37, 0x37, { /* beltEastDown, beltEastDown */
        [2] = {     0,      0, 0x1192,      0,      0,      0,      0,      0},
        [3] = {     0, 0x1198,      0,      0,      0,      0,      0,      0},
    }},
    {0x37, 0x3a, { /* beltEastDown, beltEastUp */
        [2] = {     0,      0, 0x119f,      0,      0,      0,      0,      0},
        [3] = {     0, 0x11a4,      0,      0,      0,      0,      0,      0},
    }},
    {0x37, 0x31, { /* beltEastDown, beltEast */
        [2] = {     0,      0, 0x119b,      0,      0,      0,      0,      0},
        [3] = {     0, 0x11a0,      0,      0,      0,      0,      0,      0},
    }},
    {0x34, 0x0, { /* beltNorthUp, nothing */
        [2] = {     0,      0,      0,      0, 0x51b0, 0x51af,      0,      0},
        [3] = {     0,      0,      0, 0x51b0, 0x51b6, 0x51b5, 0x51b4,      0},
        [4] = {     0,      0, 0x51b0, 0x51b6, 0x51b5, 0x51bc, 0x51bb,      0},
        [5] = {     0, 0x51b0, 0x51b6, 0x51b5, 0x51bc, 0x51bb,      0,      0},
        [6] = {     0, 0x51bd, 0x51b5, 0x51bc, 0x51bb,      0,      0,      0},
        [7] = {     0,      0, 0x519a, 0x51bb,      0,      0,      0,      0},
    }},
    {0x34, 0x34, { /* beltNorthUp, beltNorthUp */
        [2] = {     0,      0,      0,      0,      0, 0x51b6,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x51bc,      0},
    }},
    {0x34, 0x32, { /* beltNorthUp, beltNorth */
        [2] = {     0,      0,      0,      0,      0, 0x51be,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x51c3,      0},
    }},
    {0x39, 0x0, { /* beltNorthDown, nothing */
        [4] = {     0, 0x51b3, 0x51b2, 0x51b2, 0x51b2, 0x51b1,      0,      0},
        [5] = {     0,      0, 0x51ba, 0x51b9, 0x51b9, 0x51b8, 0x51b7,      0},
    }},
    {0x39, 0x39, { /* beltNorthDown, beltNorthDown */
        [4] = {     0,      0,      0,      0,      0, 0x51b2,      0,      0},
        [5] = {     0,      0,      0,      0,      0, 0x51b9, 0x51b9,      0},
    }},
    {0x39, 0x32, { /* beltNorthDown, beltNorth */
        [4] = {     0,      0,      0,      0,      0, 0x51c0,      0,      0},
        [5] = {     0,      0,      0,      0,      0, 0x51b9, 0x51c5,      0},
    }},
    {0x36, 0x0, { /* beltWestUp, nothing */
        [2] = {     0,      0, 0x11af, 0x11b0,      0,      0,      0,      0},
        [3] = {     0, 0x11b4, 0x11b5, 0x11b6, 0x11b0,      0,      0,      0},
        [4] = {     0, 0x11bb, 0x11bc, 0x11b5, 0x11b6, 0x11b0,      0,      0},
        [5] = {     0,      0, 0x11bb, 0x11bc, 0x11b5, 0x11b6, 0x11b0,      0},
        [6] = {     0,      0,      0, 0x11bb, 0x11bc, 0x11b5, 0x11bd,      0},
        [7] = {     0,      0,      0,      0, 0x11bb, 0x119a,      0,      0},
    }},
    {0x36, 0x36, { /* beltWestUp, beltWestUp */
        [2] = {     0,      0, 0x11b6,      0,      0,      0,      0,      0},
        [3] = {     0, 0x11bc,      0,      0,      0,      0,      0,      0},
    }},
    {0x36, 0x33, { /* beltWestUp, beltWest */
        [2] = {     0,      0, 0x11be,      0,      0,      0,      0,      0},
        [3] = {     0, 0x11c3,      0,      0,      0,      0,      0,      0},
    }},
    {0x3b, 0x0, { /* beltWestDown, nothing */
        [4] = {     0,      0, 0x11b1, 0x11b2, 0x11b2, 0x11b2, 0x11b3,      0},
        [5] = {     0, 0x11b7, 0x11b8, 0x11b9, 0x11b9, 0x11ba,      0,      0},
    }},
    {0x3b, 0x3b, { /* beltWestDown, beltWestDown */
        [4] = {     0,      0, 0x11b2,      0,      0,      0,      0,      0},
        [5] = {     0, 0x11b9, 0x11b9,      0,      0,      0,      0,      0},
    }},
    {0x3b, 0x33, { /* beltWestDown, beltWest */
        [4] = {     0,      0, 0x11c0,      0,      0,      0,      0,      0},
        [5] = {     0, 0x11c5, 0x11b9,      0,      0,      0,      0,      0},
    }},
    {0x58, 0x0, { /* switchShineBright, nothing */
        [3] = {     0,      0, 0x1320, 0x1321, 0x1322, 0x1323,      0,      0},
        [4] = {     0,      0, 0x1324, 0x1325, 0x1326, 0x1327,      0,      0},
    }},
    {0x5a, 0x0, { /* switchRotate, nothing */
        [3] = {     0,      0, 0x1328, 0x1329, 0x132a, 0x132b,      0,      0},
        [4] = {     0,      0, 0x132c, 0x132d, 0x132e, 0x132f,      0,      0},
    }},
    {0x5c, 0x0, { /* switchWater, nothing */
        [3] = {     0,      0, 0x1730, 0x1731, 0x1732, 0x1733,      0,      0},
        [4] = {     0,      0, 0x1734, 0x1735, 0x1736, 0x1737,      0,      0},
    }},
    {0x61, 0x0, { /* water, nothing */
        [2] = {     0,      0, 0xd194, 0x118f, 0x518f, 0x9194,      0,      0},
        [3] = {0xd18f, 0x1194, 0x5194, 0x918f, 0xd18f, 0x1194, 0x5194, 0x918f},
        [4] = {0x518f, 0x9194, 0xd194, 0x118f, 0x518f, 0x9194, 0xd194, 0x118f},
        [5] = {     0,      0, 0x5194, 0x918f, 0xd18f, 0x1194,      0,      0},
    }},
    {0x61, 0x64, { /* water, waterSouth */
        [2] = {     0,      0,      0,      0, 0x518f, 0x51a5,      0,      0},
        [3] = {     0,      0,      0,      0,      0,      0, 0x51a6, 0x918c},
    }},
    {0x61, 0x65, { /* water, waterEast */
        [2] = {     0,      0, 0x11a5, 0x118f,      0,      0,      0,      0},
        [3] = {0xd18c, 0x11a6,      0,      0,      0,      0,      0,      0},
    }},
    {0x64, 0x0, { /* waterSouth, nothing */
        [2] = {     0,      0,      0, 0x51ab, 0x5182,      0,      0,      0},
        [3] = {     0, 0x518b, 0x518a, 0x9186, 0x51aa, 0x5185, 0x5184,      0},
        [4] = {0x5186, 0x518a, 0x918b, 0x918c, 0x5189, 0x9188, 0x51a9,      0},
        [5] = {0x5189, 0x9188, 0x5188, 0x5189, 0x518c, 0x518b,      0,      0},
        [6] = {0x9186, 0x5186, 0x518a, 0x9186, 0x518c,      0,      0,      0},
        [7] = {     0,      0, 0x9188, 0x5188, 0x5189,      0,      0,      0},
    }},
    {0x65, 0x0, { /* waterEast, nothing */
        [2] = {     0,      0,      0, 0x1182, 0x11ab,      0,      0,      0},
        [3] = {     0, 0x1184, 0x1185, 0x11aa, 0xd186, 0x118a, 0x118b,      0},
        [4] = {     0, 0x11a9, 0xd188, 0x1189, 0xd18c, 0xd18b, 0x118a, 0x1186},
        [5] = {     0,      0, 0x118b, 0x118c, 0x1189, 0x1188, 0xd188, 0x1189},
        [6] = {     0,      0,      0, 0x118c, 0xd186, 0x118a, 0x1186, 0xd186},
        [7] = {     0,      0,      0, 0x1189, 0x1188, 0xd188,      0,      0},
    }},
    {0x66, 0x0, { /* waterNorth, nothing */
        [4] = {0x9183, 0x1195, 0x1196, 0x1197, 0xd197, 0x91a6, 0xd194, 0x118f},
        [5] = {     0,      0, 0x9181, 0x1190, 0x1191, 0x1198, 0x11a7, 0x918f},
    }},
    {0x67, 0x0, { /* waterWest, nothing */
        [4] = {0x518f, 0x9194, 0xd1a6, 0x9197, 0x5197, 0x5196, 0x5195, 0xd183},
        [5] = {0xd18f, 0x51a7, 0x5198, 0x5191, 0x5190, 0xd181,      0,      0},
    }},
    {0x6a, 0x0, { /* waterNorthAndWestInner, nothing */
        [4] = {0x9183, 0x1195, 0x1196, 0x1197, 0x5197, 0x5196, 0x5195, 0xd183},
        [5] = {     0,      0, 0x9181, 0x1190, 0x5190, 0xd181,      0,      0},
    }},
    {0x68, 0x0, { /* waterSouthAndEastInner, nothing */
        [2] = {     0,      0,      0, 0x1182, 0x5182,      0,      0,      0},
        [3] = {     0, 0x1184, 0x1185, 0x11aa, 0x51aa, 0x5185, 0x5184,      0},
        [4] = {     0, 0x11a9, 0xd188, 0x1189, 0x5189, 0x9188, 0x51a9,      0},
        [5] = {     0,      0, 0x118b, 0x118c, 0x518c, 0x518b,      0,      0},
        [6] = {     0,      0,      0, 0x118c, 0x518c,      0,      0,      0},
        [7] = {     0,      0,      0, 0x1189, 0x5189,      0,      0,      0},
    }},
    {0x69, 0x0, { /* waterNorthAndEastInner, nothing */
        [2] = {     0,      0,      0, 0x1182, 0x11ab, 0x11a9,      0,      0},
        [3] = {     0, 0x1184, 0x1185, 0x11aa, 0xd186, 0x118a, 0x118b,      0},
        [4] = {     0, 0x118d, 0x118e, 0x1189, 0xd18c, 0xd18b, 0x118a, 0x1186},
        [5] = {     0,      0, 0x9181, 0x1190, 0x1191, 0x1192, 0x1193, 0x1189},
    }},
    {0x6b, 0x0, { /* waterSouthAndWestInner, nothing */
        [2] = {     0,      0, 0x51a9, 0x51ab, 0x5182,      0,      0,      0},
        [3] = {     0, 0x518b, 0x518a, 0x9186, 0x51aa, 0x5185, 0x5184,      0},
        [4] = {0x5186, 0x518a, 0x918b, 0x918c, 0x5189, 0x518e, 0x518d,      0},
        [5] = {0x5189, 0x5193, 0x5192, 0x5191, 0x5190, 0xd181,      0,      0},
    }},
    {0x6c, 0x0, { /* waterSouthAndEastOuter, nothing */
        [2] = {     0,      0,      0, 0x51ab, 0x11ab,      0,      0,      0},
        [3] = {     0, 0x518b, 0x518a, 0x9186, 0xd186, 0x118a, 0x118b,      0},
        [4] = {0x5186, 0x518a, 0x918b, 0x918c, 0xd18c, 0xd18b, 0x118a, 0x1186},
        [5] = {0x5189, 0x9188, 0x5188, 0x5189, 0x1189, 0x1188, 0xd188, 0x1189},
        [6] = {0x9186, 0x5186, 0x518a, 0x9186, 0xd186, 0x118a, 0x1186, 0xd186},
        [7] = {     0,      0, 0x9188, 0x5188, 0x1188, 0xd188,      0,      0},
    }},
    {0x6d, 0x0, { /* waterNorthAndEastOuter, nothing */
        [4] = {0x1187, 0xd193, 0xd192, 0x1197, 0xd197, 0x91a6, 0xd194, 0x118f},
        [5] = {     0,      0, 0x118b, 0x118c, 0xd189, 0x5193, 0x11a8, 0x918f},
        [6] = {     0,      0,      0, 0x118c, 0xd186, 0x118a, 0x1186, 0xd186},
        [7] = {     0,      0,      0, 0x1189, 0x1188, 0xd188,      0,      0},
    }},
    {0x6e, 0x0, { /* waterNorthAndWestOuter, nothing */
        [4] = {0x518f, 0x9194, 0xd1a6, 0x9197, 0xd197, 0x91a6, 0xd194, 0x118f},
        [5] = {0xd18f, 0x51a7, 0x5198, 0x5191, 0x1191, 0x1198, 0x11a7, 0x918f},
    }},
    {0x6f, 0x0, { /* waterSouthAndWestOuter, nothing */
        [4] = {0x518f, 0x9194, 0xd1a6, 0x9197, 0x5197, 0x9192, 0x9193, 0x5187},
        [5] = {0xd18f, 0x51a8, 0x1193, 0x9189, 0x518c, 0x518b,      0,      0},
        [6] = {0x9186, 0x5186, 0x518a, 0x9186, 0x518c,      0,      0,      0},
        [7] = {     0,      0, 0x9188, 0x5188, 0x5189,      0,      0,      0},
    }},
    {0x70, 0x0, { /* rotateCW, nothing */
        [2] = {     0,      0, 0x1f00, 0x1f01, 0x1f02, 0x1f03,      0,      0},
        [3] = {     0, 0x1f04, 0x1f05, 0x1f06, 0x1f07, 0x1f08, 0x1f09,      0},
        [4] = {     0, 0xdf09, 0xdf08, 0xdf07, 0xdf06, 0xdf05, 0xdf04,      0},
        [5] = {     0,      0, 0xdf03, 0xdf02, 0xdf01, 0xdf00,      0,      0},
    }},
    {0x70, 0x70, { /* rotateCW, rotateCW */
        [2] = {     0,      0, 0x1f0b,      0,      0, 0x5f0a,      0,      0},
        [3] = {     0, 0xdf0b,      0,      0,      0,      0, 0x9f0a,      0},
    }},
    {0x71, 0x0, { /* rotateCCW, nothing */
        [2] = {     0,      0, 0x5f03, 0x5f02, 0x5f01, 0x5f00,      0,      0},
        [3] = {     0, 0x5f09, 0x5f08, 0x5f07, 0x5f06, 0x5f05, 0x5f04,      0},
        [4] = {     0, 0x9f04, 0x9f05, 0x9f06, 0x9f07, 0x9f08, 0x9f09,      0},
        [5] = {     0,      0, 0x9f00, 0x9f01, 0x9f02, 0x9f03,      0,      0},
    }},
    {0x71, 0x71, { /* rotateCCW, rotateCCW */
        [2] = {     0,      0, 0x1f0a,      0,      0, 0x5f0b,      0,      0},
        [3] = {     0, 0xdf0a,      0,      0,      0,      0, 0x9f0b,      0},
    }},
    {0x78, 0x0, { /* rotateCWOpposite, nothing */
        [2] = {     0,      0, 0x1f10, 0x1f11, 0x1f12, 0x1f13,      0,      0},
        [3] = {     0, 0x1f14, 0x1f15, 0x1f16, 0x1f17, 0x1f18, 0x1f19,      0},
        [4] = {     0, 0xdf19, 0xdf18, 0xdf17, 0xdf16, 0xdf15, 0xdf14,      0},
        [5] = {     0,      0, 0xdf13, 0xdf12, 0xdf11, 0xdf10,      0,      0},
    }},
    {0x78, 0x78, { /* rotateCWOpposite, rotateCWOpposite */
        [2] = {     0,      0, 0x1f1b,      0,      0, 0x5f1a,      0,      0},
        [3] = {     0, 0xdf1b,      0,      0,      0,      0, 0x9f1a,      0},
    }},
    {0x79, 0x0, { /* rotateCCWOpposite, nothing */
        [2] = {     0,      0, 0x5f13, 0x5f12, 0x5f11, 0x5f10,      0,      0},
        [3] = {     0, 0x5f19, 0x5f18, 0x5f17, 0x5f16, 0x5f15, 0x5f14,      0},
        [4] = {     0, 0x9f14, 0x9f15, 0x9f16, 0x9f17, 0x9f18, 0x9f19,      0},
        [5] = {     0,      0, 0x9f10, 0x9f11, 0x9f12, 0x9f13,      0,      0},
    }},
    {0x79, 0x79, { /* rotateCCWOpposite, rotateCCWOpposite */
        [2] = {     0,      0, 0x1f1a,      0,      0, 0x5f1b,      0,      0},
        [3] = {     0, 0xdf1a,      0,      0,      0,      0, 0x9f1b,      0},
    }},
    {0xb0, 0x0, { /* warpSouth, nothing */
        [2] = {     0,      0,      0, 0x1ab8, 0x5ab8,      0,      0,      0},
        [3] = {     0, 0x1ab9, 0x1ab0, 0x1ab1, 0x1ab2, 0x1ab3, 0x5ab9,      0},
        [4] = {     0, 0x9a94, 0x1abe, 0x1ab5, 0x1ab6, 0x1ab7, 0xdab9,      0},
        [5] = {     0, 0x9aba, 0x9abb, 0x9ab8, 0xdab8,      0,      0,      0},
    }},
    {0xb1, 0x0, { /* warpEast, nothing */
        [2] = {     0,      0,      0, 0x1ab8, 0x5ab8,      0,      0,      0},
        [3] = {     0, 0x1ab9, 0x1ab0, 0x1ab1, 0x1ab2, 0x1ab3, 0x5ab9,      0},
        [4] = {     0, 0x9ab9, 0x1ab4, 0x1ab5, 0x1ab6, 0x1abf, 0xda94,      0},
        [5] = {     0,      0,      0, 0x9ab8, 0xdab8, 0xdabb, 0xdaba,      0},
    }},
    {0xb2, 0x0, { /* warpNorth, nothing */
        [2] = {     0,      0,      0, 0x1ab8, 0x5ab8, 0x5abb, 0x5aba,      0},
        [3] = {     0, 0x1ab9, 0x1ab0, 0x1ab1, 0x1ab2, 0x1abd, 0x5a94,      0},
        [4] = {     0, 0x9ab9, 0x1ab4, 0x1ab5, 0x1ab6, 0x1ab7, 0xdab9,      0},
        [5] = {     0,      0,      0, 0x9ab8, 0xdab8,      0,      0,      0},
    }},
    {0xb3, 0x0, { /* warpWest, nothing */
        [2] = {     0, 0x1aba, 0x1abb, 0x1ab8, 0x5ab8,      0,      0,      0},
        [3] = {     0, 0x1a94, 0x1abc, 0x1ab1, 0x1ab2, 0x1ab3, 0x5ab9,      0},
        [4] = {     0, 0x9ab9, 0x1ab4, 0x1ab5, 0x1ab6, 0x1ab7, 0xdab9,      0},
        [5] = {     0,      0,      0, 0x9ab8, 0xdab8,      0,      0,      0},
    }},
    {0xb8, 0x0, { /* warpRed, nothing */
        [2] = {     0,      0,      0, 0x1b48, 0x5b48,      0,      0,      0},
        [3] = {     0, 0x1b49, 0x1b40, 0x1b41, 0x1b42, 0x1b43, 0x5b49,      0},
        [4] = {     0, 0x9b49, 0x1b44, 0x1b45, 0x1b46, 0x1b47, 0xdb49,      0},
        [5] = {     0,      0,      0, 0x9b48, 0xdb48,      0,      0,      0},
    }},
    {0, 0, {{0}}}
};

static const Metatile north_edge[] = {
    {0x01, 0x0, { /* flat, nothing */
        [2] = {     0,      0,      0,      0, 0x5d00, 0x5e0b,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0x5e0c, 0x5e0a, 0x5d01},
    }},
    {0x01, 0x1, { /* flat, flat */
        [2] = {     0,      0,      0, 0xdefd, 0x5d00, 0x5e0b,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0x5e0c, 0x5e0a, 0x5d01},
    }},
    {0x01, 0x5, { /* flat, slopeEast */
        [2] = {     0,      0,      0, 0xdef9, 0x5d00, 0x5e0b,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0x5e0c, 0x5e0a, 0x5d01},
    }},
    {0x01, 0x7, { /* flat, slopeWest */
        [2] = {     0,      0, 0x1ef0, 0x1ef4, 0x5d00, 0x5e0b,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0x5e0c, 0x5e0a, 0x5d01},
    }},
    {0x04, 0x0, { /* slopeSouth, nothing */
        [2] = {     0,      0,      0,      0, 0x1d12, 0x1e1c,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0x1e1d, 0x1e1e, 0x1d10},
    }},
    {0x04, 0x4, { /* slopeSouth, slopeSouth */
        [2] = {     0,      0,      0, 0x1d11, 0x1d12, 0x1e1c,      0,      0},
        [3] = {     0,      0,      0,      0,      0, 0x1e1d, 0x1e1e, 0x1d10},
    }},
    {0x05, 0x0, { /* slopeEast, nothing */
        [2] = {     0,      0,      0,      0, 0x1d1c,      0,      0,      0},
        [3] = {     0,      0,      0,      0, 0x1e20, 0x1e21,      0,      0},
        [4] = {     0,      0,      0,      0,      0, 0x1e22, 0x1e21,      0},
        [5] = {     0,      0,      0,      0,      0,      0, 0x1e23, 0x1d1c},
    }},
    {0x05, 0x5, { /* slopeEast, slopeEast */
        [2] = {     0,      0,      0, 0xde1f, 0x1d1d,      0,      0,      0},
        [3] = {     0,      0,      0,      0, 0x1e20, 0x1e21,      0,      0},
        [4] = {     0,      0,      0,      0,      0, 0x1e22, 0x1e21,      0},
        [5] = {     0,      0,      0,      0,      0,      0, 0x1e23, 0x1d1c},
    }},
    {0x05, 0x1, { /* slopeEast, flat */
        [2] = {     0,      0,      0, 0x1ef6, 0x1d1d,      0,      0,      0},
        [3] = {     0,      0,      0,      0, 0x1e20, 0x1e21,      0,      0},
        [4] = {     0,      0,      0,      0,      0, 0x1e22, 0x1e21,      0},
        [5] = {     0,      0,      0,      0,      0,      0, 0x1e23, 0x1d1c},
    }},
    {0x07, 0x0, { /* slopeWest, nothing */
        [4] = {     0,      0,      0,      0, 0x1e4d, 0x1e51, 0x1e52, 0x1d65},
    }},
    {0x07, 0x1, { /* slopeWest, flat */
        [4] = {     0,      0,      0, 0xdeea, 0x1e4d, 0x1e51, 0x1e52, 0x1d65},
    }},
    {0x07, 0x7, { /* slopeWest, slopeWest */
        [4] = {     0,      0, 0x1ee6, 0xde4e, 0x1e4d, 0x1e51, 0x1e52, 0x1d65},
    }},
    {0, 0, {{0}}}
};

static const Metatile north_join[] = {
    {0x01, 0x7, { /* flat, slopeWest */
        [2] = {     0,      0, 0x1ef0, 0x1d78,      0,      0,      0,      0},
    }},
    {0, 0, {{0}}}
};

static const Metatile west_join[] = {
    {0x01, 0x6, { /* flat, slopeNorth */
        [2] = {     0,      0,      0,      0, 0x1d7b, 0x1ef3,      0,      0},
    }},
    {0, 0, {{0}}}
};

static const Metatile south_edge[] = {
    {0x01, 0x0, { /* flat, nothing */
        [4] = {0x1d07, 0x1e0d, 0x1e0e,      0,      0,      0,      0,      0},
        [5] = {     0,      0, 0x1e0f, 0x1d04,      0,      0,      0,      0},
    }},
    {0x01, 0x1, { /* flat, flat */
        [3] = {0x1efc,      0,      0,      0,      0,      0,      0,      0},
        [4] = {0x1d07, 0x1e0d, 0x1e0e,      0,      0,      0,      0,      0},
        [5] = {     0,      0, 0x1e0f, 0x1d04,      0,      0,      0,      0},
    }},
    {0x01, 0x5, { /* flat, slopeEast */
        [3] = {0xdd18,      0,      0,      0,      0,      0,      0,      0},
        [4] = {0x1d07, 0x1e0d, 0x1e0e,      0,      0,      0,      0,      0},
        [5] = {     0,      0, 0x1e0f, 0x1d04,      0,      0,      0,      0},
    }},
    {0x01, 0x7, { /* flat, slopeWest */
        [3] = {0x1efe,      0,      0,      0,      0,      0,      0,      0},
        [4] = {0x1d07, 0x1e0d, 0x1e0e,      0,      0,      0,      0,      0},
        [5] = {     0,      0, 0x1e0f, 0x1d04,      0,      0,      0,      0},
    }},
    {0x05, 0x0, { /* slopeEast, nothing */
        [4] = {0x1d14, 0x1e24,      0,      0,      0,      0,      0,      0},
        [5] = {     0, 0x1e25, 0x1e26,      0,      0,      0,      0,      0},
        [6] = {     0,      0, 0x1e27, 0x1e28,      0,      0,      0,      0},
        [7] = {     0,      0,      0, 0x1d19,      0,      0,      0,      0},
    }},
    {0x05, 0x5, { /* slopeEast, slopeEast */
        [3] = {0x1d1a,      0,      0,      0,      0,      0,      0,      0},
        [4] = {0x1d14, 0x1e24,      0,      0,      0,      0,      0,      0},
        [5] = {     0, 0x1e25, 0x1e26,      0,      0,      0,      0,      0},
        [6] = {     0,      0, 0x1e27, 0x1e28,      0,      0,      0,      0},
        [7] = {     0,      0,      0, 0x1d19,      0,      0,      0,      0},
    }},
    {0x05, 0x1, { /* slopeEast, flat */
        [3] = {0x1efb,      0,      0,      0,      0,      0,      0,      0},
        [4] = {0x1d14, 0x1e24,      0,      0,      0,      0,      0,      0},
        [5] = {     0, 0x1e25, 0x1e26,      0,      0,      0,      0,      0},
        [6] = {     0,      0, 0x1e27, 0x1e28,      0,      0,      0,      0},
        [7] = {     0,      0,      0, 0x1d19,      0,      0,      0,      0},
    }},
    {0x07, 0x0, { /* slopeWest, nothing */
        [5] = {0x1d67, 0x1e53, 0x1e54, 0xdd27,      0,      0,      0,      0},
    }},
    {0x07, 0x7, { /* slopeWest, slopeWest */
        [5] = {0x1d28, 0x1ee7, 0x1e54, 0xdd27,      0,      0,      0,      0},
    }},
    {0x07, 0x1, { /* slopeWest, flat */
        [5] = {0xdd2a, 0x1ef1, 0x1e54, 0xdd27,      0,      0,      0,      0},
    }},
    {0x06, 0x0, { /* slopeNorth, nothing */
        [4] = {0x1d69, 0x1e5c, 0x1e5d,      0,      0,      0,      0,      0},
        [5] = {     0,      0, 0x1e5e, 0xdd20,      0,      0,      0,      0},
    }},
    {0x06, 0x6, { /* slopeNorth, slopeNorth */
        [3] = {0x1d21,      0,      0,      0,      0,      0,      0,      0},
        [4] = {0x1d69, 0x1e5c, 0x1e5d,      0,      0,      0,      0,      0},
        [5] = {     0,      0, 0x1e5e, 0xdd20,      0,      0,      0,      0},
    }},
    {0, 0, {{0}}}
};

static const Metatile east_edge[] = {
    {0x01, 0x0, { /* flat, nothing */
        [4] = {     0,      0,      0,      0,      0, 0x5e0e, 0x1e11, 0x1d08},
        [5] = {     0,      0,      0,      0, 0x1d03, 0x1e10,      0,      0},
    }},
    {0x01, 0x1, { /* flat, flat */
        [3] = {     0,      0,      0,      0,      0,      0,      0, 0x5efc},
        [4] = {     0,      0,      0,      0,      0, 0x5e0e, 0x1e11, 0x1d08},
        [5] = {     0,      0,      0,      0, 0x1d03, 0x1e10,      0,      0},
    }},
    {0x01, 0x6, { /* flat, slopeNorth */
        [3] = {     0,      0,      0,      0,      0,      0,      0, 0x1eff},
        [4] = {     0,      0,      0,      0,      0, 0x5e0e, 0x1e11, 0x1d08},
        [5] = {     0,      0,      0,      0, 0x1d03, 0x1e10,      0,      0},
    }},
    {0x01, 0x4, { /* flat, slopeSouth */
        [3] = {     0,      0,      0,      0,      0,      0,      0, 0x1d0f},
        [4] = {     0,      0,      0,      0,      0, 0x5e0e, 0x1e11, 0x1d08},
        [5] = {     0,      0,      0,      0, 0x1d03, 0x1e10,      0,      0},
    }},
    {0x06, 0x0, { /* slopeNorth, nothing */
        [5] = {     0,      0,      0,      0, 0x1d26, 0x1ee2, 0x1ee3, 0x1d6b},
    }},
    {0x06, 0x6, { /* slopeNorth, slopeNorth */
        [5] = {     0,      0,      0,      0, 0x1d26, 0x1ee2, 0x1ee5, 0xdd25},
    }},
    {0x06, 0x1, { /* slopeNorth, flat */
        [5] = {     0,      0,      0,      0, 0x1d26, 0x1ee2, 0x1ef2, 0xdd23},
    }},
    {0x04, 0x0, { /* slopeSouth, nothing */
        [4] = {     0,      0,      0,      0,      0,      0, 0x1e17, 0x1d13},
        [5] = {     0,      0,      0,      0,      0, 0x1e18, 0x1e19,      0},
        [6] = {     0,      0,      0,      0, 0x1e1a, 0x1e1b,      0,      0},
        [7] = {     0,      0,      0,      0, 0x1d0e,      0,      0,      0},
    }},
    {0x04, 0x1, { /* slopeSouth, flat */
        [3] = {     0,      0,      0,      0,      0,      0,      0, 0xdefa},
        [4] = {     0,      0,      0,      0,      0,      0, 0x1e17, 0x1d13},
        [5] = {     0,      0,      0,      0,      0, 0x1e18, 0x1e19},
        [6] = {     0,      0,      0,      0, 0x1e1a, 0x1e1b,      0,      0},
        [7] = {     0,      0,      0,      0, 0x1d0e,      0,      0,      0},
    }},
    {0x04, 0x4, { /* slopeSouth, slopeSouth */
        [3] = {     0,      0,      0,      0,      0,      0,      0, 0x1d0d},
        [4] = {     0,      0,      0,      0,      0,      0, 0x1e17, 0x1d13},
        [5] = {     0,      0,      0,      0,      0, 0x1e18, 0x1e19},
        [6] = {     0,      0,      0,      0, 0x1e1a, 0x1e1b,      0,      0},
        [7] = {     0,      0,      0,      0, 0x1d0e,      0,      0,      0},
    }},
    {0x07, 0x0, { /* slopeWest, nothing */
        [4] = {     0,      0,      0,      0,      0, 0x1e58, 0x1e59, 0x1d2b},
        [5] = {     0,      0,      0,      0, 0x1d2d, 0x1e5a,      0,      0},
    }},
    {0x07, 0x7, { /* slopeWest, slopeWest */
        [3] = {     0,      0,      0,      0,      0,      0,      0, 0x1d2c},
        [4] = {     0,      0,      0,      0,      0, 0x1e58, 0x1e59, 0x1d2b},
        [5] = {     0,      0,      0,      0, 0x1d2d, 0x1e5a,      0,      0},
    }},
    {0, 0, {{0}}}
};

static const Metatile west_edge[] = {
    {0x01, 0x0, { /* flat, nothing */
        [2] = {     0,      0, 0x1e0b, 0x1d00,      0,      0,      0,      0},
        [3] = {0x1d01, 0x1e0a, 0x1e0c,      0,      0,      0,      0,      0},
    }},
    {0x01, 0x1, { /* flat, flat */
        [2] = {     0,      0, 0x1e0b, 0x1d00, 0x9efd,      0,      0,      0},
        [3] = {0x1d01, 0x1e0a, 0x1e0c,      0,      0,      0,      0,      0},
    }},
    {0x01, 0x6, { /* flat, slopeNorth */
        [2] = {     0,      0, 0x1e0b, 0x1d00, 0x1ef5, 0x1ef3,      0,      0},
        [3] = {0x1d01, 0x1e0a, 0x1e0c,      0,      0,      0,      0,      0},
    }},
    {0x01, 0x4, { /* flat, slopeSouth */
        [2] = {     0,      0, 0x1e0b, 0x1d00, 0x1ef8,      0,      0,      0},
        [3] = {0x1d01, 0x1e0a, 0x1e0c,      0,      0,      0,      0,      0},
    }},
    {0x06, 0x0, { /* slopeNorth, nothing */
        [4] = {0x1d6c, 0x1ee0, 0x1ee1, 0xde4f, 0x1e5b,      0,      0,      0},
    }},
    {0x06, 0x6, { /* slopeNorth, slopeNorth */
        [4] = {0x1d6c, 0x1ee0, 0x1ee1, 0xde4f, 0x1e5b, 0x1ee4,      0,      0},
    }},
    {0x06, 0x1, { /* slopeNorth, flat */
        [4] = {0x1d6c, 0x1ee0, 0x1ee1, 0xde4f, 0xdeeb,      0,      0,      0},
    }},
    {0x04, 0x0, { /* slopeSouth, nothing */
        [2] = {     0,      0,      0, 0x1d0b,      0,      0,      0,      0},
        [3] = {     0,      0, 0x1e14, 0x1e13,      0,      0,      0,      0},
        [4] = {     0, 0x1e14, 0x1e15,      0,      0,      0,      0,      0},
        [5] = {0x1d0a, 0x1e16,      0,      0,      0,      0,      0,      0},
    }},
    {0x04, 0x1, { /* slopeSouth, flat */
        [2] = {     0,      0,      0, 0x1d0b, 0xdef7,      0,      0,      0},
        [3] = {     0,      0, 0x1e14, 0x1e13,      0,      0,      0,      0},
        [4] = {     0, 0x1e14, 0x1e15,      0,      0,      0,      0,      0},
        [5] = {0x1d0a, 0x1e16,      0,      0,      0,      0,      0,      0},
    }},
    {0x04, 0x4, { /* slopeSouth, slopeSouth */
        [2] = {     0,      0,      0, 0x1d0b, 0xde12,      0,      0,      0},
        [3] = {     0,      0, 0x1e14, 0x1e13,      0,      0,      0,      0},
        [4] = {     0, 0x1e14, 0x1e15,      0,      0,      0,      0,      0},
        [5] = {0x1d0a, 0x1e16,      0,      0,      0,      0,      0,      0},
    }},
    {0x05, 0x0, { /* slopeEast, nothing */
        [2] = {     0,      0, 0x1e4a, 0x1d15,      0,      0,      0,      0},
        [3] = {0x1d17, 0x1e4b, 0x1e4c,      0,      0,      0,      0,      0},
    }},
    {0x05, 0x5, { /* slopeEast, slopeEast */
        [2] = {     0,      0, 0x1e4a, 0x1d15, 0x1d16,      0,      0,      0},
        [3] = {0x1d17, 0x1e4b, 0x1e4c,      0,      0,      0,      0,      0},
    }},
    {0, 0, {{0}}}
};

static const Metatile both_edges[] = {
    {0x06, 0x0, { /* slopeNorth, nothing */
        [4] = {0x1d1f, 0x1ee8, 0x1ee9, 0xde4f, 0xdeeb,      0,      0,      0},
        [5] = {     0,      0, 0x1e5e, 0xdd20,      0,      0,      0,      0},
    }},
    {0x06, 0x6, { /* slopeNorth, slopeNorth */
        [4] = {0x1d1f, 0x1ee8, 0x1ee9, 0xde4f, 0x1e5b,      0,      0,      0},
        [5] = {     0,      0, 0x1e5e, 0xdd20,      0,      0,      0,      0},
    }},
    {0x06, 0x1, { /* slopeNorth, flat */
        [4] = {0x1d1f, 0x1ee8, 0x1ee9, 0xde4f, 0xdeeb,      0,      0,      0},
        [5] = {     0,      0, 0x1e5e, 0xdd20,      0,      0,      0,      0},
    }},
    {0x07, 0x0, { /* slopeWest, nothing */
        [4] = {     0,      0,      0,      0, 0x1e4d, 0x1e55, 0x1e56, 0x1d2e},
        [5] = {     0,      0,      0, 0x1d2c, 0x1d2d, 0x1e5a,      0,      0},
    }},
    {0x07, 0x1, { /* slopeWest, flat */
        [4] = {     0,      0,      0, 0xdeea, 0x1e4d, 0x1e55, 0x1e56, 0x1d2e},
        [5] = {     0,      0,      0, 0x1d2c, 0x1d2d, 0x1e5a,      0,      0},
    }},
    {0x07, 0x7, { /* slopeWest, slopeWest */
        [4] = {0x1e4d, 0x1e51, 0x1ee6, 0xde4e, 0x1e4d, 0x1e55, 0x1e56, 0x1d2e},
        [5] = {     0,      0,      0, 0x1d2c, 0x1d2d, 0x1e5a,      0,      0},
    }},
    {0, 0, {{0}}}
};
