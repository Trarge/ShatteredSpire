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
        this.sendMessage({
            type,
            fields
        });
    }

    sendMessage(message) {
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

    // 5. 客户端发送顺序回合出牌命令
    guest.sendMessage({
        type: "GAME_MESSAGE",
        payload: {
            action: "PLAY_CARD",
            sequence: 1,
            handIndex: 1,
            target: {
                side: "ENEMY",
                index: 0
            }
        }
    });

    const command = await host.waitFor(
        "GAME_MESSAGE",
        message => (
            message.senderPlayerId === 1 &&
            message.payload &&
            message.payload.action === "PLAY_CARD" &&
            message.payload.sequence === 1
        )
    );

    console.log("Host received play command:", command.payload);

    // 6. 房主广播覆盖全部卡牌效果类型的出牌结果
    const allEffectEvents = [
        {
            eventIndex: 0,
            type: "CARD_PLAYED",
            playerId: 1,
            cardUid: 501,
            cardId: "strike",
            upgraded: false
        },
        {
            eventIndex: 1,
            type: "DAMAGE",
            playerId: 1,
            target: {
                side: "ENEMY",
                index: 0
            },
            requested: 6,
            amount: 6,
            blocked: 0
        },
        {
            eventIndex: 2,
            type: "BLOCK",
            playerId: 1,
            requested: 5,
            amount: 5,
            blockAfter: 5
        },
        {
            eventIndex: 3,
            type: "DRAW",
            playerId: 1,
            amount: 2,
            handCount: 7,
            drawCount: 3,
            discardCount: 2
        },
        {
            eventIndex: 4,
            type: "GAIN_ENERGY",
            playerId: 1,
            amount: 1,
            energyAfter: 2
        },
        {
            eventIndex: 5,
            type: "APPLY_STATUS",
            target: {
                side: "ENEMY",
                index: 0
            },
            status: "VULNERABLE",
            stacks: 2,
            duration: 0,
            stacksAfter: 2
        },
        {
            eventIndex: 6,
            type: "HEAL",
            playerId: 1,
            amount: 4,
            hpAfter: 70
        },
        {
            eventIndex: 7,
            type: "TRANSFORM",
            target: {
                side: "SELF",
                index: 1
            },
            attribute: "MAX_HP",
            delta: 2,
            before: 80,
            after: 82
        },
        {
            eventIndex: 8,
            type: "DELIVER",
            playerId: 1,
            targetPlayerId: 0,
            cardUid: 502,
            cardId: "glass_orb"
        },
        {
            eventIndex: 9,
            type: "GRANT_POWER",
            playerId: 1,
            power: "metallicize",
            stacks: 3,
            stacksAfter: 3
        },
        {
            eventIndex: 10,
            type: "EXHAUST_HAND",
            playerId: 1,
            filter: "NON_ATTACK",
            requestedCount: 0,
            exhaustedCount: 2,
            cardUids: [601, 602]
        },
        {
            eventIndex: 11,
            type: "ADD_CARD",
            playerId: 1,
            cardId: "wound",
            pile: "DISCARD",
            amount: 1
        },
        {
            eventIndex: 12,
            type: "DOUBLE",
            playerId: 1,
            attribute: "STRENGTH",
            before: 3,
            after: 6
        },
        {
            eventIndex: 13,
            type: "GROW",
            playerId: 1,
            cardUid: 701,
            cardId: "glass_orb",
            oldBonus: 0,
            newBonus: 5
        },
        {
            eventIndex: 14,
            type: "LOCK",
            playerId: 1,
            lock: "NO_DRAW",
            active: true
        },
        {
            eventIndex: 15,
            type: "RELIC_TRIGGERED",
            playerId: 1,
            relicId: "burning_blood",
            amount: 6
        },
        {
            eventIndex: 16,
            type: "TURN_CHANGED",
            phase: "ENEMY",
            turn: 1
        }
    ];

    host.sendMessage({
        type: "GAME_MESSAGE",
        payload: {
            action: "PLAY_CARD_RESULT",
            sequence: 1,
            success: true,
            events: allEffectEvents,
            snapshot: {
                phase: "PLAYER",
                turn: 1,
                activePlayerId: 1,
                players: [
                    {
                        playerId: 0,
                        hp: 80,
                        maxHp: 80,
                        block: 0,
                        energy: 3,
                        hand: [
                            {
                                cardUid: 401,
                                cardId: "defend",
                                upgraded: false
                            }
                        ],
                        drawCount: 7,
                        discardCount: 0,
                        exhaustCount: 0
                    },
                    {
                        playerId: 1,
                        hp: 70,
                        maxHp: 82,
                        block: 5,
                        energy: 2,
                        hand: [
                            {
                                cardUid: 501,
                                cardId: "strike",
                                upgraded: false
                            }
                        ],
                        handCount: 7,
                        drawCount: 3,
                        discardCount: 4,
                        exhaustCount: 2
                    }
                ],
                enemies: [
                    {
                        enemyIndex: 0,
                        hp: 20,
                        maxHp: 30,
                        block: 0
                    }
                ]
            }
        }
    });

    const result = await guest.waitFor(
        "GAME_MESSAGE",
        message => (
            message.senderPlayerId === 0 &&
            message.payload &&
            message.payload.action === "PLAY_CARD_RESULT" &&
            Array.isArray(message.payload.events) &&
            message.payload.events.length === allEffectEvents.length
        )
    );

    if (
        result.payload.events[7].attribute !== "MAX_HP" ||
        result.payload.events[10].cardUids.length !== 2 ||
        result.payload.snapshot.players[1].maxHp !== 82 ||
        !Array.isArray(result.payload.snapshot.players[0].hand) ||
        !Array.isArray(result.payload.snapshot.players[1].hand)
    ) {
        throw new Error(
            "Nested battle payload was modified by Node"
        );
    }

    console.log(
        "Guest received complete battle result:",
        result.payload.events.length,
        "events"
    );

    // 7. 顺序回合的END_TURN也必须转发给房主
    guest.sendMessage({
        type: "GAME_MESSAGE",
        payload: {
            action: "END_TURN",
            sequence: 2
        }
    });

    const endTurn = await host.waitFor(
        "GAME_MESSAGE",
        message => (
            message.senderPlayerId === 1 &&
            message.payload &&
            message.payload.action === "END_TURN"
        )
    );

    console.log("Host received end turn:", endTurn.payload);

    // 8. 房主可以发送定向消息，且只有目标玩家收到
    host.sendMessage({
        type: "GAME_MESSAGE_TO",
        targetPlayerId: 1,
        payload: {
            action: "PLAYER_NOTICE",
            message: "targeted response"
        }
    });

    const targeted = await guest.waitFor(
        "GAME_MESSAGE_TO",
        message => (
            message.targetPlayerId === 1 &&
            message.senderPlayerId === 0 &&
            message.payload &&
            message.payload.action === "PLAYER_NOTICE"
        )
    );

    console.log("Guest received targeted message:", targeted.payload);

    // 9. 普通玩家不能伪造定向消息
    guest.sendMessage({
        type: "GAME_MESSAGE_TO",
        targetPlayerId: 0,
        payload: {
            action: "PLAYER_NOTICE",
            message: "forged"
        }
    });

    const targetedReject = await guest.waitFor(
        "REJECT",
        message => message.fields[0] === "NOT_HOST"
    );

    console.log(
        "Guest targeted message rejected:",
        targetedReject.fields
    );

    // 10. 旧fields格式必须被拒绝
    guest.send("GAME_MESSAGE", ["PLAY_CARD", "1", "0"]);

    const invalidMessage = await guest.waitFor(
        "REJECT",
        message => message.fields[0] === "INVALID_GAME_MESSAGE"
    );

    console.log(
        "Old GAME_MESSAGE rejected:",
        invalidMessage.fields
    );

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
