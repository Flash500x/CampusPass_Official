from flask import Flask, request, jsonify
from datetime import datetime, timedelta

app = Flask(__name__)

# -------------------------------------------------
# IN-MEMORY "DATABASE"
# -------------------------------------------------
STUDENTS = {
    "C98A1005": {
        "name": "ABIN S MANOJ",
        "roll": "MB21ECE012",
        "dept": "ECE S6",
        "late_count": 2,
        "active": True
    },
    "11223344": {
        "name": "SANDRA SURESH",
        "roll": "MB24ECE021",
        "dept": "ECE S2",
        "late_count": 0,
        "active": True
    }
}

MAX_LATE_ALLOWED = 5
APPROVING_FACULTY = "Dr. Ramesh Kumar"

# -------------------------------------------------
@app.route("/verify", methods=["POST"])
def verify():
    data = request.get_json()
    uid = data.get("uid", "").upper()

    if not uid:
        return jsonify({
            "status": "DENIED",
            "reason": "Invalid UID"
        })

    student = STUDENTS.get(uid)

    if not student:
        return jsonify({
            "status": "DENIED",
            "reason": "Unknown card"
        })

    if not student["active"]:
        return jsonify({
            "status": "DENIED",
            "reason": "Student disabled"
        })

    # ---- POLICY LOGIC ----
    if student["late_count"] >= MAX_LATE_ALLOWED:
        return jsonify({
            "status": "DENIED",
            "reason": "Late limit exceeded"
        })

    # ---- AUTHORITATIVE TIME ----
    now = datetime.now()
    valid_until = now + timedelta(minutes=5)

    # ---- UPDATE STATE ----
    student["late_count"] += 1

    # ---- RESPONSE ----
    return jsonify({
        "status": "VERIFIED",
        "name": student["name"],
        "roll": student["roll"],
        "dept": student["dept"],
        "late_count": student["late_count"],
        "faculty": APPROVING_FACULTY,
        "ticket_type": "LATE_ATTENDANCE",
        "valid_until": valid_until.strftime("%H:%M"),
        "header": "LATE ATTENDANCE TICKET",
        "footer": "Student permitted to enter class with attendance"
    })


# -------------------------------------------------
if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000)
