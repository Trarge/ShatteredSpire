const {Room}=require("./room");
const crypto = require("crypto");

class RoomManager{
    constructor(){
        this.rooms = new Map();
    }

    generateRoomCode(){
        for(let attempt = 0; attempt<20; attempt++){
            const roomCode = crypto.randomBytes(3).toString("hex").toUpperCase();
            if (!this.rooms.has(roomCode)) {
                return roomCode;
            }
        }

        throw new Error("ROOM_CODE_GENERATION_FAILED");
    }

    createRoom(hostSocket, hostName) {
        const code = this.generateRoomCode();
        const room = new Room(code, hostSocket, hostName);

        this.rooms.set(code, room);
        return room;
    }

    getRoom(code) {
        if (typeof code !== "string") {
            return null;
        }

        const normalizedCode = code.trim().toUpperCase();
        return this.rooms.get(normalizedCode) || null;
    }

    joinRoom(code, socket, name) {
        const room = this.getRoom(code);

        if (!room) {
            throw new Error("ROOM_NOT_FOUND");
        }

        room.addPlayer(socket, name);
        return room;
    }

    findBySocket(socket) {
        for (const room of this.rooms.values()) {
            if (room.players.has(socket)) {
                return room;
            }
        }

        return null;
    }

    removePlayer(socket){
        const room = this.findBySocket(socket);
        if(!room){
            return null;
        }

        const result = room.removePlayer(socket);

        if (room.isEmpty()) {
            this.rooms.delete(room.code);
        }
        
        return {
            room,
            player: result.player,
            hostLeft: result.hostLeft
        };
    }

    deleteRoom(code) {
        return this.rooms.delete(code);
    }

    roomCount() {
        return this.rooms.size;
    }
}

module.exports = {
    RoomManager
};