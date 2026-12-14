const MAX_PLAYERS = 5;

class Room {
    constructor(code, hostSocket, hostName) {
        this.code = code;
        this.hostSocket = hostSocket;
        this.players = new Map();
        this.started = false;
        this.cpuStatMultiplier = 1;

        this.addPlayer(hostSocket, hostName);
    }

    findAvailablePlayerId() {
        const usedIds = new Set(
            Array.from(this.players.values())
                .map(player => player.playerId)
        );

        for (let playerId = 0; playerId < MAX_PLAYERS; ++playerId) {
            if (!usedIds.has(playerId)) {
                return playerId;
            }
        }

        return -1;
    }

    addPlayer(socket, name) {
        if (this.started) {
            throw new Error("ROOM_ALREADY_STARTED");
        }

        if (this.players.size >= MAX_PLAYERS) {
            throw new Error("ROOM_FULL");
        }

        if (this.players.has(socket)) {
            throw new Error("PLAYER_ALREADY_IN_ROOM");
        }

        const playerId = this.findAvailablePlayerId();

        if (playerId < 0) {
            throw new Error("NO_PLAYER_SLOT");
        }

        const player = {
            playerId,
            name,
            ready: false,
            connected: true
        };

        this.players.set(socket, player);
        return player;
    }

    removePlayer(socket) {
        const player = this.players.get(socket);

        this.players.delete(socket);

        const hostLeft = (socket === this.hostSocket);

        if (hostLeft) {
            this.hostSocket = null;
        }

        return {
            player,
            hostLeft
        };
    }

    setReady(socket, ready) {
        const player = this.players.get(socket);

        if (!player) {
            throw new Error("PLAYER_NOT_IN_ROOM");
        }

        if (this.started) {
            throw new Error("ROOM_ALREADY_STARTED");
        }

        player.ready = Boolean(ready);
        return player;
    }

    canStart() {
        if (this.started || this.players.size < 2) {
            return false;
        }

        for (const player of this.players.values()) {
            if (!player.connected || !player.ready) {
                return false;
            }
        }

        return true;
    }

    start() {
        if (!this.canStart()) {
            throw new Error("PLAYERS_NOT_READY");
        }

        this.started = true;

        // 当前规则：CPU只有一个，数值倍率等于玩家数量。
        this.cpuStatMultiplier = Math.max(
            1,
            this.players.size
        );
    }

    isEmpty() {
        return this.players.size === 0;
    }

    playerFor(socket) {
        return this.players.get(socket) || null;
    }

    socketForPlayerId(playerId) {
        for (const [socket, player] of this.players) {
            if (player.playerId === playerId) {
                return socket;
            }
        }

        return null;
    }

    toRoomStateMessage() {
        const fields = [
            this.code,
            "COOP_VS_CPU",
            this.started ? "1" : "0",
            String(this.cpuStatMultiplier),
            String(this.players.size)
        ];

        for (const player of this.players.values()) {
            fields.push(String(player.playerId));
            fields.push(player.name);
            fields.push(player.ready ? "1" : "0");
            fields.push(player.connected ? "1" : "0");
        }

        return {
            type: "ROOM_STATE",
            fields
        };
    }
}

module.exports = {
    MAX_PLAYERS,
    Room
};
