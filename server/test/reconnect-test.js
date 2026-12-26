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

    close() {
        this.socket.close(1000, "reconnect test");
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

async function connect(name) {
    const client = new Client(name);
    await client.open();
    client.send({ type: "HELLO", fields: [name] });
    await client.waitFor(message => message.type === "WELCOME");
    return client;
}

async function main() {
    const host = await connect("Host");
    const guest = await connect("Guest");

    host.send({ type: "CREATE_ROOM", fields: ["Host"] });
    const created = await host.waitFor(message => message.type === "ROOM_CREATED");
    const roomCode = created.fields[0];

    guest.send({ type: "JOIN_ROOM", fields: [roomCode, "Guest"] });
    const joined = await guest.waitFor(message => message.type === "JOINED_ROOM");
    const guestToken = joined.fields[2];
    if (!guestToken) throw new Error("guest did not receive reconnect token");

    host.send({ type: "READY", fields: ["1"] });
    guest.send({ type: "READY", fields: ["1"] });
    await host.waitFor(message =>
        message.type === "ROOM_STATE" && message.fields[7] === "1" && message.fields[11] === "1");

    host.send({ type: "START_REQUEST", fields: [] });
    await host.waitFor(message => message.type === "START");
    await guest.waitFor(message => message.type === "START");

    // 模拟成员真正掉线：房主必须收到 connected=0，且槽位暂不删除。
    guest.close();
    const offlineState = await host.waitFor(message =>
        message.type === "ROOM_STATE" &&
        message.fields.length >= 13 &&
        message.fields[9] === "1" &&
        message.fields[12] === "0");
    if (offlineState.fields[4] !== "2") {
        throw new Error("disconnect removed the player before grace timeout");
    }

    // 新 socket 携带 token 用同一房间码加入，应回到原 playerId=1。
    const resumedGuest = await connect("Guest");
    resumedGuest.send({
        type: "JOIN_ROOM",
        fields: [roomCode, "Guest", guestToken]
    });
    const resumed = await resumedGuest.waitFor(message => message.type === "JOINED_ROOM");
    if (resumed.fields[1] !== "1" || resumed.fields[3] !== "1") {
        throw new Error("guest did not resume original slot");
    }

    const resumedStart = await resumedGuest.waitFor(message => message.type === "START");
    if (!resumedStart.fields[1]) {
        throw new Error("resumed guest did not receive original START config");
    }

    const onlineState = await host.waitFor(message =>
        message.type === "ROOM_STATE" &&
        message.fields.length >= 13 &&
        message.fields[4] === "2" &&
        message.fields[12] === "1");
    if (onlineState.fields[9] !== "1") {
        throw new Error("resumed guest did not keep playerId=1");
    }

    host.send({
        type: "GAME_MESSAGE",
        payload: { action: "PLAYER_DISCONNECTED", sequence: 0 }
    });
    const resumedNotice = await resumedGuest.waitFor(message =>
        message.type === "GAME_MESSAGE" &&
        message.senderPlayerId === 0 &&
        message.payload.action === "PLAYER_DISCONNECTED");
    if (!resumedNotice) throw new Error("resumed guest stopped receiving room messages");

    host.close();
    resumedGuest.close();
    console.log("Reconnect integration test passed.");
}

main().catch(error => {
    console.error(error.message);
    process.exit(1);
});
