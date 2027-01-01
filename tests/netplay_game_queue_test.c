/* The datagrams of the game before a network match, inside the framework's own session. */
#include "rnet_session.c"

#include <stdio.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static RNetSession session;

static void Arrives(int seat, unsigned number, size_t size)
{
    static RNetDecodedPacket in, out;
    rnet_u8 wire[RNET_MAX_PACKET];
    rnet_u8 data[RNET_GAME_DATA_MAX] = {(rnet_u8)number, (rnet_u8)(number >> 8)};
    const int length = rnet_proto_encode_game(wire, sizeof(wire), 7, 1, (rnet_u8)seat, data, size);
    CHECK(length > 0);
    memset(&out, 0, sizeof(out));
    CHECK(rnet_proto_decode(wire, (size_t)length, 7, &out) == 0);
    in = out;
    handle_decoded(&session, &in);
}

int main(void)
{
    rnet_u8 data[RNET_GAME_DATA_MAX], wire[RNET_MAX_PACKET];
    static rnet_u8 large[RNET_GAME_DATA_MAX + 1];
    int from, count[3] = {0}, last[3] = {0};
    session.cfg.session_id = 1;
    session.wire_slot = 0;
    session.phase = RNET_PHASE_RUNNING;

    /* What the receiver would not take is not sent. */
    CHECK(rnet_proto_encode_game(wire, sizeof(wire), 7, 1, 1, large, sizeof(large)) < 0);
    CHECK(rnet_proto_encode_game(wire, sizeof(wire), 7, 1, 1, large, sizeof(large) - 1) > 0);

    /* In order. */
    for (unsigned i = 0; i < 5; ++i) Arrives(1, i, 2 + i);
    for (int i = 0; i < 5; ++i) CHECK(rnet_session_take_game(&session, data, sizeof(data), &from) == 2 + i && from == 1 && data[0] == i);
    CHECK(!rnet_session_take_game(&session, data, sizeof(data), &from));

    /* A flood: the newest of it stays, and so does what another seat said before and after. */
    Arrives(2, 1, 2);
    for (unsigned i = 0; i < 1000; ++i) Arrives(1, i, RNET_GAME_DATA_MAX);
    Arrives(2, 2, 2);
    Arrives(0, 9, 2);                        /* our own seat, and one that nobody can have */
    Arrives(200, 9, 2);
    while (rnet_session_take_game(&session, data, sizeof(data), &from)) {
        const int number = data[0] | data[1] << 8;
        CHECK((from == 1 || from == 2) && (!count[from] || number == last[from] + 1));
        ++count[from];
        last[from] = number;
    }
    CHECK(count[1] == RNET_GAME_QUEUE_SEAT && last[1] == 999 && count[2] == 2 && last[2] == 2);

    /* Several floods at once: never more than there is room for. */
    for (unsigned i = 0; i < 3000; ++i) Arrives(1 + (int)(i % 7), i, 2);
    CHECK(session.game_count == RNET_GAME_QUEUE);
    puts("game queue passed");
    return 0;
}
