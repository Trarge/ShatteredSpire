const WebSocket = require("ws");

const URL = "ws://127.0.0.1:34567";

class TestClient {
    constructor(name) {
        this.name = name;
        this.socket = null;
        this.messages = [];
        this.waiters = [];
    }

    connect() {
        return new Promise((resolve, reject) => {
            this.socket = new WebSocket(URL);

            this.socket.on("open", resolve);
            this.socket.on("error", reject);

            this.socket.on("message", data => {
                let message;

                try {
                    message = JSON.parse(data.toString());
                } catch (error) {
                    reject(new Error(
                        `${this.name} received invalid JSON`
                    ));
                    return;
                }

                this.messages.push(message);
                this.flushWaiters();
            });
        });
    }

    send(type, fields = []) {
        const message = { type, fields };

        this.socket.send(JSON.stringify(message));
        console.log(
            `${this.name} ->`,
            JSON.stringify(message)
        );
    }

    waitFor(type, predicate = () => true, timeoutMs = 5000) {
        return new Promise((resolve, reject) => {
            const waiter = {
                type,
                predicate,
                resolve,
                timeout: null
            };

            waiter.timeout = setTimeout(() => {
                const index = this.waiters.indexOf(waiter);

                if (index >= 0) {
                    this.waiters.splice(index, 1);
                }

                reject(new Error(
                    `${this.name} timed out waiting for ${type}`
                ));
            }, timeoutMs);

            this.waiters.push(waiter);
            this.flushWaiters();
        });
    }

    flushWaiters() {
        for (let i = 0; i < this.waiters.length;) {
            const waiter = this.waiters[i];

            const messageIndex = this.messages.findIndex(
                message =>
                    message.type === waiter.type &&
                    waiter.predicate(message)
            );

            if (messageIndex < 0) {
                ++i;
                continue;
            }

            const [message] =
                this.messages.splice(messageIndex, 1);

            this.waiters.splice(i, 1);
            clearTimeout(waiter.timeout);

            console.log(
                `${this.name} <-`,
                JSON.stringify(message)
            );

            waiter.resolve(message);
        }
    }

    close() {
        if (this.socket) {
            this.socket.close(1000, "Test complete");
        }
    }
}

function roomStateHasPlayers(message, count) {
    return (
        message.type === "ROOM_STATE" &&
        message.fields[4] === String(count)
    );
}

function roomStateAllReady(message) {
    if (!roomStateHasPlayers(message, 2)) {
        return false;
    }

    const hostReady = message.fields[7] === "1";
    const guestReady = message.fields[11] === "1";

    return hostReady && guestReady;
}

async function main() {
    const host = new TestClient("Host");
    const guest = new TestClient("Guest");

    await host.connect();
    await guest.connect();

    host.send("HELLO", ["Host"]);
    guest.send("HELLO", ["Guest"]);

    await host.waitFor("WELCOME");
    await guest.waitFor("WELCOME");

    // 1. 房主创建房间
    host.send("CREATE_ROOM", ["Host"]);

    const created = await host.waitFor("ROOM_CREATED");
    const roomCode = created.fields[0];

    console.log("Room code:", roomCode);

    // 2. 客户端加入
    guest.send("JOIN_ROOM", [roomCode, "Guest"]);

    const joined = await guest.waitFor("JOINED_ROOM");

    if (
        joined.fields[0] !== roomCode ||
        joined.fields[1] !== "1"
    ) {
        throw new Error(
            "JOINED_ROOM did not assign the correct player id"
        );
    }

    await host.waitFor(
        "ROOM_STATE",
        message => roomStateHasPlayers(message, 2)
    );

    await guest.waitFor(
        "ROOM_STATE",
        message => roomStateHasPlayers(message, 2)
    );

    // 3. 双方准备
    host.send("READY", ["1"]);
    guest.send("READY", ["1"]);

    await host.waitFor(
        "ROOM_STATE",
        roomStateAllReady
    );

    await guest.waitFor(
        "ROOM_STATE",
        roomStateAllReady
    );

    // 4. 房主开始游戏
    host.send("START_REQUEST", []);

    const hostStart = await host.waitFor("START");
    const guestStart = await guest.waitFor("START");

    if (
        hostStart.fields[1] !== guestStart.fields[1]
    ) {
        throw new Error("Seed mismatch between clients");
    }

    console.log(
        "CPU multiplier:",
        guestStart.fields[3]
    );

    // 5. 客户端发送战斗消息
    guest.send(
        "GAME_MESSAGE",
        ["PLAY_CARD", "1", "0"]
    );

    const command = await host.waitFor(
        "GAME_MESSAGE",
        message => (
            message.fields[0] === "1" &&
            message.fields[1] === "PLAY_CARD"
        )
    );

    console.log("Host received command:", command.fields);

    // 6. 房主广播战斗事件
    host.send(
        "GAME_MESSAGE",
        ["EVENT", "DAMAGE", "7"]
    );

    const event = await guest.waitFor(
        "GAME_MESSAGE",
        message => (
            message.fields[0] === "0" &&
            message.fields[1] === "EVENT"
        )
    );

    console.log("Guest received event:", event.fields);

    host.close();
    guest.close();

    console.log("");
    console.log("Room integration test passed.");
}

main().catch(error => {
    console.error("");
    console.error("Room integration test failed:");
    console.error(error.message);
    process.exit(1);
});
