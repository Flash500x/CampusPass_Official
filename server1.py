from flask import Flask, request, jsonify
import sqlite3
import requests
from datetime import datetime, timedelta

app = Flask(__name__)

# ================= CONFIG =================
DB = "campus.db"

BOT_TOKEN = "8588260830:AAH-uKoRXKxf_JNYM6AQWRKIXJV8M5wuAgs"
FACULTY_CHAT_ID = "5955999736"

MAX_LATE_ALLOWED = 5
FACULTY_NAME = "Dr. Ramesh Kumar"

# ================= MEMORY =================
# uid -> status
pending_requests = {}

# ================= HELPERS =================
def get_db():
    return sqlite3.connect(DB)

def send_telegram(text):
    url = f"https://api.telegram.org/bot{BOT_TOKEN}/sendMessage"
    payload = {
        "chat_id": FACULTY_CHAT_ID,
        "text": text
    }
    requests.post(url, json=payload)

# ================= VERIFY =================
@app.route("/verify", methods=["POST"])
def verify():
    data = request.get_json()
    uid = data.get("uid", "").strip().upper()

    if not uid:
        return jsonify({"status": "DENIED", "reason": "Invalid UID"})

    db = get_db()
    cur = db.cursor()

    cur.execute("""
        SELECT name, roll, dept, late_count, active
        FROM students WHERE uid=?
    """, (uid,))
    row = cur.fetchone()

    if not row:
        return jsonify({"status": "DENIED", "reason": "Unknown card"})

    name, roll, dept, late_count, active = row

    if not active:
        return jsonify({"status": "DENIED", "reason": "Student disabled"})

    if late_count >= MAX_LATE_ALLOWED:
        return jsonify({"status": "DENIED", "reason": "Late limit exceeded"})

    # ---------- TELEGRAM REQUEST ----------
    pending_requests[uid] = "PENDING"

    message = (
        "🔔 LATE ENTRY REQUEST\n\n"
        f"Name: {name}\n"
        f"Roll: {roll}\n"
        f"Dept: {dept}\n"
        f"Late Count: {late_count}\n\n"
        "Reply with:\n"
        f"APPROVE {uid}\n"
        f"DENY {uid}"
    )

    send_telegram(message)

    return jsonify({
        "status": "PENDING",
        "message": "Waiting for faculty approval"
    })

# ================= STATUS POLL =================
@app.route("/status", methods=["GET"])
def status():
    uid = request.args.get("uid", "").strip().upper()

    if uid not in pending_requests:
        return jsonify({"status": "NONE"})

    return jsonify({"status": pending_requests[uid]})

# ================= TELEGRAM WEBHOOK (POLLING STYLE) =================
@app.route("/telegram", methods=["POST"])
def telegram():
    data = request.get_json()

    if "message" not in data:
        return "OK"

    text = data["message"].get("text", "")
    chat_id = str(data["message"]["chat"]["id"])

    if chat_id != FACULTY_CHAT_ID:
        return "OK"

    parts = text.strip().split()
    if len(parts) != 2:
        return "OK"

    command, uid = parts
    uid = uid.upper()

    if uid not in pending_requests:
        return "OK"

    if command == "APPROVE":
        pending_requests[uid] = "APPROVED"

        db = get_db()
        cur = db.cursor()

        cur.execute("""
            UPDATE students SET late_count = late_count + 1 WHERE uid=?
        """, (uid,))

        cur.execute("""
            INSERT INTO late_log (uid, timestamp, faculty)
            VALUES (?, ?, ?)
        """, (uid, datetime.now().isoformat(), FACULTY_NAME))

        db.commit()
        db.close()

        send_telegram(f"✅ APPROVED: {uid}")

    elif command == "DENY":
        pending_requests[uid] = "DENIED"
        send_telegram(f"❌ DENIED: {uid}")

    return "OK"

# ================= RUN =================
if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000)
