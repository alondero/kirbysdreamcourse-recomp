"""A bad network between two local peers: every datagram is late, some much later than their
followers, some never arrive. Peer n sends to `ports[n]`."""
import heapq
import random
import select
import socket
import threading
import time


class UdpProxy:
    def __init__(self, delay=0.02, jitter=0.0, loss=0.0, seed=1):
        self.delay, self.jitter, self.loss = delay, jitter, loss
        self.random = random.Random(seed)
        self.sockets = [socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for _ in range(2)]
        for each in self.sockets:
            each.bind(('127.0.0.1', 0))
        self.ports = [each.getsockname()[1] for each in self.sockets]
        self.peers = [None, None]
        self.passed = self.lost = 0
        self.stopping = False
        self.thread = threading.Thread(target=self.run, daemon=True)

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *_):
        self.stopping = True
        self.thread.join()
        for each in self.sockets:
            each.close()

    def run(self):
        waiting, number = [], 0
        while not self.stopping:
            pause = min(0.01, max(0.0, waiting[0][0] - time.monotonic())) if waiting else 0.01
            for ready in select.select(self.sockets, [], [], pause)[0]:
                side = self.sockets.index(ready)
                try:
                    data, self.peers[side] = ready.recvfrom(65536)
                except OSError:
                    continue
                if self.random.random() < self.loss:
                    self.lost += 1
                    continue
                number += 1
                due = time.monotonic() + self.delay + self.random.uniform(0, self.jitter)
                heapq.heappush(waiting, (due, number, 1 - side, data))
            while waiting and waiting[0][0] <= time.monotonic():
                _, _, side, data = heapq.heappop(waiting)
                if self.peers[side]:
                    try:
                        self.sockets[side].sendto(data, self.peers[side])
                        self.passed += 1
                    except OSError:
                        pass
