const WebSocket = require("ws");

const url = "ws://127.0.0.1:34567";

const socket = new WebSocket(url);

const timeout = setTimeout(() => {
    console.error("Test timed out");
    socket.terminate();
    process.exit(1);
}, 5000);

socket.on("open", () => {
    console.log("Connected to", url);

    const message = {
        type: "HELLO",
        fields: [
            "Alice"
        ]
    };

    console.log("Sending:", JSON.stringify(message));
    socket.send(JSON.stringify(message));
});

socket.on("message", (data) => {
    const text = data.toString();
    console.log("Received:", text);

    let message;

    try {
        message = JSON.parse(text);
    } catch (error) {
        console.error("Invalid JSON from server:", error.message);
        clearTimeout(timeout);
        socket.close();
        process.exit(1);
        return;
    }

    if (message.type === "ECHO") {
        console.log("Echo test passed");
        clearTimeout(timeout);
        socket.close(1000, "Test complete");
    }
});

socket.on("close", () => {
    console.log("Connection closed");
    clearTimeout(timeout);
});

socket.on("error", (error) => {
    console.error("Client error:", error.message);
    clearTimeout(timeout);
    process.exit(1);
});