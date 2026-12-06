const {
    WebSocketServer,
    WebSocket
} = require("ws");

const HOST = "0.0.0.0";
const PORT = 34567;

const server = new WebSocketServer({
    host: HOST,
    port: PORT
});

let nextConnectionId = 1;

function sendJson(socket, message) {
    if (socket.readyState !== WebSocket.OPEN) {
        return;
    }

    socket.send(JSON.stringify(message));
}

server.on("listening", () => {
    console.log(
        `WebSocket echo server listening on ws://${HOST}:${PORT}`
    );
});

server.on("connection", (socket, request) => {
    const connectionId = nextConnectionId++;
    const remoteAddress =
        request.socket.remoteAddress || "unknown";

    console.log(
        `[connection ${connectionId}] connected from ${remoteAddress}`
    );

    sendJson(socket, {
        type: "WELCOME",
        fields: [
            String(connectionId),
            "Connected to ShatteredSpire echo server"
        ]
    });

    socket.on("message", (data, isBinary) => {
        if (isBinary) {
            sendJson(socket, {
                type: "ERROR",
                fields: [
                    "BINARY_NOT_SUPPORTED",
                    "The first version only accepts JSON text"
                ]
            });
            return;
        }

        const text = data.toString();
        console.log(
            `[connection ${connectionId}] received: ${text}`
        );

        let message;

        try {
            message = JSON.parse(text);
        } catch (error) {
            sendJson(socket, {
                type: "ERROR",
                fields: [
                    "INVALID_JSON",
                    error.message
                ]
            });
            return;
        }

        if (
            typeof message !== "object" ||
            message === null ||
            typeof message.type !== "string"
        ) {
            sendJson(socket, {
                type: "ERROR",
                fields: [
                    "INVALID_MESSAGE",
                    "Message must contain a string type field"
                ]
            });
            return;
        }

        const fields = Array.isArray(message.fields)
            ? message.fields.map(value => String(value))
            : [];

        sendJson(socket, {
            type: "ECHO",
            fields: [
                message.type,
                ...fields
            ]
        });
    });

    socket.on("close", (code, reasonBuffer) => {
        const reason = reasonBuffer.toString();
        console.log(
            `[connection ${connectionId}] disconnected ` +
            `code=${code} reason=${reason || "none"}`
        );
    });

    socket.on("error", (error) => {
        console.error(
            `[connection ${connectionId}] socket error:`,
            error.message
        );
    });
});

server.on("error", (error) => {
    console.error("WebSocket server error:", error.message);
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