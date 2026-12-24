const WebSocket = require("ws");

const URL = "ws://127.0.0.1:34567";

class Client {
    constructor(name) {
        this.name = name;
        this.messages = [];
        this.waiters = [];
        this.socket = new WebSocket(URL);
        this.socket.on("message", data => {
            this.messages.push(JSON.parse(data.toString()));
            this.flush();
        });
    }

    open() {
        return new Promise((resolve, reject) => {
            this.socket.once("open", resolve);
            this.socket.once("error", reject);
        });
    }

    send(message) {
        this.socket.send(JSON.stringify(message));
    }

    waitFor(predicate, timeoutMs = 3000) {
        return new Promise((resolve, reject) => {
            const waiter = { predicate, resolve };
            waiter.timer = setTimeout(() => {
                this.waiters = this.waiters.filter(item => item !== waiter);
                reject(new Error(`${this.name} timed out`));
            }, timeoutMs);
            this.waiters.push(waiter);
            this.flush();
        });
    }

    flush() {
        for (let i = 0; i < this.waiters.length;) {
            const waiter = this.waiters[i];
            const index = this.messages.findIndex(waiter.predicate);
            if (index < 0) {
                ++i;
                continue;
            }
            const [message] = this.messages.splice(index, 1);
            clearTimeout(waiter.timer);
            this.waiters.splice(i, 1);
            waiter.resolve(message);
        }
    }
}

function assert(condition, message) {
    if (!condition) throw new Error(message);
}

async function main() {
    const host = new Client("Host");
    const guest = new Client("Guest");
    await Promise.all([host.open(), guest.open()]);

    host.send({ type: "HELLO", fields: ["Host"] });
    guest.send({ type: "HELLO", fields: ["Guest"] });
    await host.waitFor(message => message.type === "WELCOME");
    await guest.waitFor(message => message.type === "WELCOME");

    host.send({ type: "CREATE_ROOM", fields: ["Host"] });
    const created = await host.waitFor(message => message.type === "ROOM_CREATED");
    guest.send({ type: "JOIN_ROOM", fields: [created.fields[0], "Guest"] });
    await guest.waitFor(message => message.type === "JOINED_ROOM");
    host.send({ type: "READY", fields: ["1"] });
    guest.send({ type: "READY", fields: ["1"] });
    await host.waitFor(message =>
        message.type === "ROOM_STATE" && message.fields[7] === "1" && message.fields[11] === "1");
    host.send({ type: "START_REQUEST", fields: [] });
    await host.waitFor(message => message.type === "START");
    await guest.waitFor(message => message.type === "START");

    // 角色选择：成员不能指定 slot，Node 只写入真实 senderPlayerId。
    guest.send({
        type: "GAME_MESSAGE",
        payload: { action: "SELECT_CHARACTER", characterId: "silent" }
    });
    const selected = await host.waitFor(message =>
        message.type === "GAME_MESSAGE" &&
        message.senderPlayerId === 1 &&
        message.payload.action === "SELECT_CHARACTER");
    assert(selected.payload.slot === undefined, "client supplied a slot");
    assert(selected.payload.characterId === "silent", "characterId changed");

    host.send({
        type: "GAME_MESSAGE",
        payload: {
            action: "CHARACTER_SELECTION_STATE",
            players: [
                { playerId: 0, name: "Host", characterId: "ironclad", ready: true },
                { playerId: 1, name: "Guest", characterId: "silent", ready: true }
            ]
        }
    });
    const state = await guest.waitFor(message =>
        message.type === "GAME_MESSAGE" &&
        message.senderPlayerId === 0 &&
        message.payload.action === "CHARACTER_SELECTION_STATE");
    assert(state.payload.players[1].characterId === "silent", "character state changed");

    // 地图选择和战斗命令都先到房主。
    guest.send({
        type: "GAME_MESSAGE",
        payload: { action: "MAP_SELECT_NODE", nodeId: 3 }
    });
    await host.waitFor(message =>
        message.type === "GAME_MESSAGE" &&
        message.senderPlayerId === 1 &&
        message.payload.action === "MAP_SELECT_NODE" &&
        message.payload.nodeId === 3);

    guest.send({
        type: "GAME_MESSAGE",
        payload: { action: "PLAY_CARD", sequence: 7, handIndex: 2, targetIndex: 0 }
    });
    const command = await host.waitFor(message =>
        message.type === "GAME_MESSAGE" &&
        message.senderPlayerId === 1 &&
        message.payload.action === "PLAY_CARD");
    assert(command.payload.sequence === 7 && command.payload.targetIndex === 0,
        "play command fields changed");

    // 房主结果里的 events 和 snapshot 必须原样广播。
    host.send({
        type: "GAME_MESSAGE",
        payload: {
            action: "PLAY_CARD_RESULT",
            sequence: 7,
            success: true,
            events: [
                {
                    type: "ENEMY_HIT",
                    enemyIndex: 0,
                    playerIndex: -1,
                    amount: 6,
                    blocked: 0,
                    statusName: "",
                    relicId: ""
                }
            ],
            snapshot: {
                phase: "PLAYER",
                turn: 1,
                activeSlot: 1,
                activePlayerId: 1,
                players: [{ hand: [{ cardId: "strike", cardUid: 42 }] }],
                enemies: [{ hp: 14 }]
            }
        }
    });
    const result = await guest.waitFor(message =>
        message.type === "GAME_MESSAGE" &&
        message.senderPlayerId === 0 &&
        message.payload.action === "PLAY_CARD_RESULT");
    assert(result.payload.sequence === 7, "sequence changed");
    assert(result.payload.events[0].type === "ENEMY_HIT", "event changed");
    assert(result.payload.snapshot.players[0].hand[0].cardUid === 42, "snapshot changed");

    guest.send({
        type: "GAME_MESSAGE",
        payload: { action: "END_TURN", sequence: 8 }
    });
    await host.waitFor(message =>
        message.type === "GAME_MESSAGE" &&
        message.senderPlayerId === 1 &&
        message.payload.action === "END_TURN" &&
        message.payload.sequence === 8);

    // 房主只把拒绝发送给对应成员。
    host.send({
        type: "GAME_MESSAGE_TO",
        targetPlayerId: 1,
        payload: {
            action: "ACTION_REJECTED",
            command: "PLAY_CARD",
            sequence: 7,
            reason: "NOT_YOUR_TURN"
        }
    });
    const rejected = await guest.waitFor(message =>
        message.type === "GAME_MESSAGE_TO" && message.targetPlayerId === 1);
    assert(rejected.payload.action === "ACTION_REJECTED", "targeted reject changed");

    host.socket.close();
    guest.socket.close();
    console.log("Flow message integration test passed.");
}

main().catch(error => {
    console.error(error.message);
    process.exit(1);
});
