const crypto = require("crypto");
const {
    WebSocketServer,
    WebSocket
} = require("ws");

const { RoomManager } = require("./roomManager");

const HOST = "0.0.0.0";
const PORT = 34567;

const server = new WebSocketServer({
    host: HOST,
    port: PORT
});

const roomManager = new RoomManager();

// WebSocket连接 -> { name, room }
const contexts = new Map();

// 为后台日志生成简短摘要，只保留排查协议所需字段（动作、序号、玩家、卡牌等）。
// 不会序列化整份 RunState / snapshot，避免日志刷屏和泄露完整卡组。
function summarizePacket(message) {
    if (!message || typeof message !== "object") {
        return "";
    }

    const payload = message.payload;

    if (payload && typeof payload === "object") {
        const fields = [];
        if (payload.action !== undefined) fields.push(`action=${payload.action}`);
        if (payload.sequence !== undefined) fields.push(`seq=${payload.sequence}`);
        if (payload.characterId !== undefined) fields.push(`char=${payload.characterId}`);
        if (payload.ready !== undefined) fields.push(`ready=${payload.ready}`);
        if (payload.nodeId !== undefined) fields.push(`node=${payload.nodeId}`);
        if (payload.handIndex !== undefined) fields.push(`hand=${payload.handIndex}`);
        if (payload.targetIndex !== undefined) fields.push(`target=${payload.targetIndex}`);
        if (payload.cardId !== undefined) fields.push(`card=${payload.cardId}`);
        if (message.senderPlayerId !== undefined) {
            fields.push(`from=${message.senderPlayerId}`);
        }
        if (message.targetPlayerId !== undefined) {
            fields.push(`to=${message.targetPlayerId}`);
        }
        return fields.length > 0 ? ` ${fields.join(" ")}` : "";
    }

    if (Array.isArray(message.fields) && message.fields.length > 0) {
        if (["ROOM_STATE", "START", "REJECT"].includes(message.type)) {
            return ` fields=${message.fields.join(",")}`;
        }
    }
    return "";
}

// 记录一条收发日志。调用位置：sendObject() 发送前、handleMessage() 收到并
// 基础校验后。NETWORK_LOG=0 可以关闭，便于自动化测试保持安静。
function logPacket(direction, socket, message) {
    if (process.env.NETWORK_LOG === "0") {
        return;
    }

    const context = getContext(socket);
    const player = context && context.room
        ? context.room.playerFor(socket)
        : null;
    const peer = socket._spirePeer || "unknown";
    const playerId = player ? player.playerId : "-";

    console.log(
        `[net ${direction}] peer=${peer} player=${playerId} ${message.type}${summarizePacket(message)}`
    );
}

function sendObject(socket, message) {
    if (socket.readyState !== WebSocket.OPEN) {
        return;
    }

    logPacket("OUT", socket, message);
    socket.send(JSON.stringify(message));
}

function sendJson(socket, type, fields = []) {
    sendObject(socket, {type,fields});
}

function sendReject(socket, code, detail) {
    sendJson(socket, "REJECT", [code, detail]);
}

function getContext(socket) {            //查看上下文是否存在该socket的申请房间记录，来判断时候已在房间中
    return contexts.get(socket) || null;
}

function broadcastRoom(room) {          
    const state = room.toRoomStateMessage();

    for (const socket of room.players.keys()) {
        sendJson(
            socket,
            state.type,
            state.fields
        );
    }
}

function closeRoom(room, reason) {
    for (const socket of room.players.keys()) {
        sendReject(socket, "ROOM_CLOSED", reason);
        socket.close(4000, reason);
    }

    roomManager.rooms.delete(room.code);
}

function requireRoomContext(socket) {     
    const context = getContext(socket);

    if (!context || !context.room) {
        sendReject(
            socket,
            "NOT_IN_ROOM",
            "Join a room first"
        );
        return null;
    }

    return context;
}

function handleCreateRoom(socket, message) {
    const current = getContext(socket);

    if (current && current.room) {
        sendReject(
            socket,
            "ALREADY_IN_ROOM",
            "Leave the current room first"
        );
        return;
    }

    const name = message.fields[0] || "Host";
    const room = roomManager.createRoom(socket, name);
    const player = room.playerFor(socket);

    contexts.set(socket, { name, room });

    sendJson(socket, "ROOM_CREATED", [
        room.code,
        String(player.playerId)
    ]);

    broadcastRoom(room);
}

function handleJoinRoom(socket, message) {
    const current = getContext(socket);

    if (current && current.room) {
        sendReject(
            socket,
            "ALREADY_IN_ROOM",
            "Leave the current room first"
        );
        return;
    }

    const roomCode = String(message.fields[0] || "").trim().toUpperCase();

    const name = message.fields[1] || "Player";

    try {
        const room = roomManager.joinRoom(
            roomCode,
            socket,
            name
        );

        contexts.set(socket, {
            name,
            room
        });

        const player = room.playerFor(socket);

        if (!player) {
            sendReject(
                socket,
                "PLAYER_NOT_IN_ROOM",
                "Player is missing"
            );
            return;
        }

        sendJson(socket, "JOINED_ROOM", [
            room.code,
            String(player.playerId)
        ]);

        broadcastRoom(room);
    } catch (error) {
        sendReject(
            socket,
            error.message,
            "Unable to join room"
        );
    }
}

function handleReady(socket, message) {
    const context = requireRoomContext(socket);

    if (!context) {
        return;
    }

    const ready = message.fields[0] === "1";

    try {
        context.room.setReady(socket, ready);
        broadcastRoom(context.room);
    } catch (error) {
        sendReject(
            socket,
            error.message,
            "Unable to change ready state"
        );
    }
}

function createSeed() {
    const seed = crypto
        .randomBytes(4)
        .readUInt32BE(0);

    return seed === 0 ? 1 : seed;
}

function handleStartRequest(socket) {
    const context = requireRoomContext(socket);

    if (!context) {
        return;
    }

    const room = context.room;

    if (room.hostSocket !== socket) {
        sendReject(
            socket,
            "NOT_HOST",
            "Only the host can start"
        );
        return;
    }

    try {
        room.start();
    } catch (error) {
        sendReject(
            socket,
            error.message,
            "Players are not ready"
        );
        return;
    }

    const seed = createSeed();

    const fields = [
        "COOP_VS_CPU",
        String(seed),
        String(room.players.size),
        String(room.cpuStatMultiplier)
    ];

    for (const memberSocket of room.players.keys()) {
        sendJson(
            memberSocket,
            "START",
            fields
        );
    }
}

function handleGameMessage(socket, message) {
    const context = requireRoomContext(socket);

    if (!context) {
        return;
    }

    const room = context.room;

    if (!room.started) {
        sendReject(
            socket,
            "GAME_NOT_STARTED",
            "Start the game first"
        );
        return;
    }

    const sender = room.playerFor(socket);

    if (!sender) {
        sendReject(
            socket,
            "PLAYER_NOT_IN_ROOM",
            "Player is missing"
        );
        return;
    }

    // 在消息最前面附加发送者playerId。
   
    if (
    typeof message.payload !== "object" ||
    message.payload === null ||
    Array.isArray(message.payload)
)   {
    sendReject(
        socket,
        "INVALID_GAME_MESSAGE",
        "GAME_MESSAGE requires an object payload"
    );
    return;
    }

    const forwarded = {
    type: "GAME_MESSAGE",
    senderPlayerId: sender.playerId,
    payload: message.payload
    };

    if (socket === room.hostSocket) {
    for (const memberSocket of room.players.keys()) {
        if (memberSocket !== socket) {
            sendObject(memberSocket, forwarded);
        }
    }
    }
    else if (
    room.hostSocket &&
    room.hostSocket.readyState === WebSocket.OPEN
    ) {
        sendObject(room.hostSocket, forwarded);
    }
}

function handleGameMessageTo(socket, message) {
    const context = requireRoomContext(socket);

    if (!context) {
        return;
    }

    const room = context.room;

    if (!room.started) {
        sendReject(
            socket,
            "GAME_NOT_STARTED",
            "Start the game first"
        );
        return;
    }

    if (socket !== room.hostSocket) {
        sendReject(
            socket,
            "NOT_HOST",
            "Only the host can send targeted game messages"
        );
        return;
    }

    if (
        typeof message.payload !== "object" ||
        message.payload === null ||
        Array.isArray(message.payload)
    ) {
        sendReject(
            socket,
            "INVALID_GAME_MESSAGE",
            "GAME_MESSAGE_TO requires an object payload"
        );
        return;
    }

    const targetPlayerId = Number(message.targetPlayerId);

    if (!Number.isInteger(targetPlayerId) || targetPlayerId < 0) {
        sendReject(
            socket,
            "INVALID_TARGET_PLAYER",
            "targetPlayerId is invalid"
        );
        return;
    }

    const targetSocket = room.socketForPlayerId(targetPlayerId);

    if (!targetSocket) {
        sendReject(
            socket,
            "TARGET_NOT_IN_ROOM",
            "Target player is not in the room"
        );
        return;
    }

    const sender = room.playerFor(socket);

    sendObject(targetSocket, {
        type: "GAME_MESSAGE_TO",
        targetPlayerId,
        senderPlayerId: sender ? sender.playerId : 0,
        payload: message.payload
    });
}

function removeSocketFromRoom(socket) {
    const result = roomManager.removePlayer(socket);

    contexts.delete(socket);

    if (!result) {
        return;
    }

    if (result.hostLeft) {
        closeRoom(
            result.room,
            "Host left the room"
        );
        return;
    }

    if (!result.room.isEmpty()) {
        broadcastRoom(result.room);
    }
}

function handleLeave(socket) {
    const context = getContext(socket);

    if (!context || !context.room) {
        sendReject(
            socket,
            "NOT_IN_ROOM",
            "No room to leave"
        );
        return;
    }

    removeSocketFromRoom(socket);
    sendJson(socket, "LEFT_ROOM", []);
}

function handleMessage(socket, data, isBinary) {    //主要message处理函数
    if (isBinary) {
        sendReject(
            socket,
            "BINARY_NOT_SUPPORTED",
            "Send JSON text"
        );
        return;
    }

    let message;

    try {
        message = JSON.parse(data.toString());
    } catch (error) {
        sendReject(
            socket,
            "INVALID_JSON",
            error.message
        );
        return;
    }

    if (
        typeof message !== "object" ||
        message === null ||
        typeof message.type !== "string"
    ) {
        sendReject(
            socket,
            "INVALID_MESSAGE",
            "Message requires a string type"
        );
        return;
    }

    if (!Array.isArray(message.fields)) {
        message.fields = [];
    }

    logPacket("IN", socket, message);

    switch (message.type) {
        case "HELLO":
            sendJson(socket, "WELCOME", [
                "Connected to ShatteredSpire relay"
            ]);
            break;

        case "CREATE_ROOM":
            handleCreateRoom(socket, message);
            break;

        case "JOIN_ROOM":
            handleJoinRoom(socket, message);
            break;

        case "READY":
            handleReady(socket, message);
            break;

        case "START_REQUEST":
            handleStartRequest(socket);
            break;

        case "GAME_MESSAGE":
            handleGameMessage(socket, message);
            break;

        case "GAME_MESSAGE_TO":
            handleGameMessageTo(socket, message);
            break;

        case "LEAVE":
            handleLeave(socket);
            break;

        case "PING":
            sendJson(socket, "PONG", []);
            break;

        default:
            sendReject(
                socket,
                "UNKNOWN_MESSAGE",
                `Unknown type: ${message.type}`
            );
            break;
    }
}

server.on("listening", () => {
    console.log(
        `WebSocket room relay listening on ws://${HOST}:${PORT}`
    );
});

server.on("connection", (socket, request) => {
    const remoteAddress =
        request.socket.remoteAddress || "unknown";

    socket._spirePeer = remoteAddress;

    console.log(
        `Client connected from ${remoteAddress}`
    );

    sendJson(socket, "WELCOME", [
        "Connected to ShatteredSpire relay"
    ]);

    socket.on("message", (data, isBinary) => {
        handleMessage(socket, data, isBinary);
    });

    socket.on("close", () => {
        removeSocketFromRoom(socket);
    });

    socket.on("error", (error) => {
        console.error(
            "Socket error:",
            error.message
        );
    });
});

server.on("error", (error) => {
    console.error(
        "WebSocket server error:",
        error.message
    );
});

function shutdown(signal) {
    console.log(`Received ${signal}, shutting down...`);

    for (const client of server.clients) {
        client.close(1001, "Server shutting down");
    }

    server.close(() => {
        console.log("WebSocket server closed");
        process.exit(0);
    });

    setTimeout(() => {
        process.exit(0);
    }, 1000).unref();
}

process.on("SIGINT", () => shutdown("SIGINT"));
process.on("SIGTERM", () => shutdown("SIGTERM"));
