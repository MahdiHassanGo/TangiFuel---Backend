require("dotenv").config();

const express = require("express");
const cors = require("cors");
const mongoose = require("mongoose");

const app = express();

app.use(cors());
app.use(express.json());

const PORT = process.env.PORT || 5000;

// IMPORTANT:
// 0.0.0.0 allows ESP32 / phone / other devices on same Wi-Fi
// to access the backend using your laptop Wi-Fi IP.
const HOST = "0.0.0.0";

function normalizeUid(uid) {
  return String(uid || "")
    .replace(/[^0-9a-fA-F]/g, "")
    .toUpperCase();
}

// =============================
// MongoDB Schemas
// =============================
const userSchema = new mongoose.Schema(
  {
    uid: {
      type: String,
      required: true,
      unique: true,
      index: true,
    },
    name: {
      type: String,
      required: true,
    },
    role: {
      type: String,
      enum: ["user", "admin"],
      default: "user",
    },
    balance: {
      type: Number,
      default: 0,
    },
    maxAllowedLiters: {
      type: Number,
      default: 2,
    },
    pricePerLiter: {
      type: Number,
      default: 122,
    },
    status: {
      type: String,
      enum: ["active", "blocked"],
      default: "active",
    },
  },
  { timestamps: true }
);

const transactionSchema = new mongoose.Schema(
  {
    uid: {
      type: String,
      required: true,
      index: true,
    },
    userName: {
      type: String,
      default: "",
    },
    type: {
      type: String,
      enum: ["fuel", "recharge", "invalid", "denied"],
      default: "fuel",
    },
    fuelDispensed: {
      type: Number,
      default: 0,
    },
    cost: {
      type: Number,
      default: 0,
    },
    rechargeAmount: {
      type: Number,
      default: 0,
    },
    balanceBefore: {
      type: Number,
      default: 0,
    },
    balanceAfter: {
      type: Number,
      default: 0,
    },
    status: {
      type: String,
      default: "Completed",
    },
    source: {
      type: String,
      default: "hardware",
    },
  },
  { timestamps: true }
);

const User = mongoose.model("User", userSchema);
const Transaction = mongoose.model("Transaction", transactionSchema);

// =============================
// Health Check
// =============================
app.get("/api/health", (req, res) => {
  res.json({
    ok: true,
    message: "TangiFuel backend running",
    time: new Date().toISOString(),
  });
});

// =============================
// Seed Default Data
// =============================
app.post("/api/seed", async (req, res, next) => {
  try {
    const user = await User.findOneAndUpdate(
      { uid: "59C6D311" },
      {
        uid: "59C6D311",
        name: "User 01",
        role: "user",
        balance: 500,
        maxAllowedLiters: 2,
        pricePerLiter: 122,
        status: "active",
      },
      { upsert: true, new: true }
    );

    const admin = await User.findOneAndUpdate(
      { uid: "ADMIN0001" },
      {
        uid: "ADMIN0001",
        name: "Admin",
        role: "admin",
        balance: 0,
        maxAllowedLiters: 0,
        pricePerLiter: 122,
        status: "active",
      },
      { upsert: true, new: true }
    );

    res.json({
      message: "Seed data created",
      user,
      admin,
    });
  } catch (e) {
    next(e);
  }
});

// =============================
// Hardware Auth
// ESP32 calls:
// GET /api/hardware/auth/59C6D311
//
// Response:
// OK,500,2,122
// or
// DENY,NO_USER
// =============================
app.get("/api/hardware/auth/:uid", async (req, res, next) => {
  try {
    const uid = normalizeUid(req.params.uid);

    console.log(`[AUTH] UID received: ${uid}`);

    const user = await User.findOne({ uid });

    res.type("text/plain");

    if (!user) {
      console.log(`[AUTH] DENY,NO_USER for UID ${uid}`);
      return res.send("DENY,NO_USER");
    }

    if (user.status !== "active") {
      console.log(`[AUTH] DENY,BLOCKED for UID ${uid}`);
      return res.send("DENY,BLOCKED");
    }

    const response = `OK,${Math.round(user.balance)},${user.maxAllowedLiters},${user.pricePerLiter}`;

    console.log(`[AUTH] ${response}`);

    return res.send(response);
  } catch (e) {
    next(e);
  }
});

// =============================
// Hardware Transaction
// ESP32 calls:
// POST /api/hardware/transaction
//
// Body:
// {
//   "uid": "59C6D311",
//   "fuelDispensed": 2.0,
//   "cost": 244,
//   "status": "Completed"
// }
//
// Backend deducts MongoDB balance here.
// =============================
app.post("/api/hardware/transaction", async (req, res, next) => {
  try {
    const uid = normalizeUid(req.body.uid);
    const fuelDispensed = Number(req.body.fuelDispensed || 0);
    const cost = Number(req.body.cost || 0);
    const status = req.body.status || "Completed";

    console.log("[TX] Incoming transaction:");
    console.log({
      uid,
      fuelDispensed,
      cost,
      status,
    });

    if (!uid) {
      return res.status(400).json({
        error: "UID is required",
      });
    }

    if (fuelDispensed <= 0) {
      return res.status(400).json({
        error: "Fuel dispensed must be positive",
      });
    }

    if (cost <= 0) {
      return res.status(400).json({
        error: "Cost must be positive",
      });
    }

    const user = await User.findOne({ uid });

    if (!user) {
      await Transaction.create({
        uid,
        type: "invalid",
        status: "Unknown RFID card",
        source: "hardware",
      });

      return res.status(404).json({
        error: "User not found",
      });
    }

    if (user.status !== "active") {
      await Transaction.create({
        uid,
        userName: user.name,
        type: "denied",
        status: "Blocked user",
        source: "hardware",
      });

      return res.status(403).json({
        error: "User blocked",
      });
    }

    if (fuelDispensed > user.maxAllowedLiters) {
      await Transaction.create({
        uid,
        userName: user.name,
        type: "denied",
        fuelDispensed,
        cost,
        balanceBefore: user.balance,
        balanceAfter: user.balance,
        status: "Limit exceeded",
        source: "hardware",
      });

      return res.status(400).json({
        error: "Limit exceeded",
        maxAllowedLiters: user.maxAllowedLiters,
      });
    }

    if (user.balance < cost) {
      await Transaction.create({
        uid,
        userName: user.name,
        type: "denied",
        fuelDispensed,
        cost,
        balanceBefore: user.balance,
        balanceAfter: user.balance,
        status: "Low balance",
        source: "hardware",
      });

      return res.status(400).json({
        error: "Low balance",
        balance: user.balance,
        cost,
      });
    }

    const balanceBefore = user.balance;
    const balanceAfter = Number((balanceBefore - cost).toFixed(2));

    user.balance = balanceAfter;
    await user.save();

    const tx = await Transaction.create({
      uid,
      userName: user.name,
      type: "fuel",
      fuelDispensed,
      cost,
      balanceBefore,
      balanceAfter,
      status,
      source: "hardware",
    });

    console.log(`[TX] Saved. ${balanceBefore} - ${cost} = ${balanceAfter}`);

    return res.status(201).json({
      message: "Transaction saved",
      uid,
      fuelDispensed,
      cost,
      balanceBefore,
      balanceAfter,
      transaction: tx,
      user,
    });
  } catch (e) {
    next(e);
  }
});

// =============================
// Users
// =============================
app.get("/api/users", async (req, res, next) => {
  try {
    const users = await User.find().sort({ createdAt: -1 });
    res.json(users);
  } catch (e) {
    next(e);
  }
});

app.get("/api/users/by-uid/:uid", async (req, res, next) => {
  try {
    const uid = normalizeUid(req.params.uid);
    const user = await User.findOne({ uid });

    if (!user) {
      return res.status(404).json({
        error: "User not found",
      });
    }

    res.json(user);
  } catch (e) {
    next(e);
  }
});

app.post("/api/users", async (req, res, next) => {
  try {
    const uid = normalizeUid(req.body.uid);

    const user = await User.create({
      uid,
      name: req.body.name || `User ${uid}`,
      balance: Number(req.body.balance || 0),
      maxAllowedLiters: Number(req.body.maxAllowedLiters || 2),
      pricePerLiter: Number(req.body.pricePerLiter || 122),
      status: req.body.status || "active",
    });

    res.status(201).json(user);
  } catch (e) {
    next(e);
  }
});

// =============================
// Recharge
// =============================
app.patch("/api/users/:uid/recharge", async (req, res, next) => {
  try {
    const uid = normalizeUid(req.params.uid);
    const amount = Number(req.body.amount || 0);

    if (amount <= 0) {
      return res.status(400).json({
        error: "Recharge amount must be positive",
      });
    }

    const user = await User.findOne({ uid });

    if (!user) {
      return res.status(404).json({
        error: "User not found",
      });
    }

    const balanceBefore = user.balance;
    const balanceAfter = Number((balanceBefore + amount).toFixed(2));

    user.balance = balanceAfter;
    await user.save();

    const tx = await Transaction.create({
      uid,
      userName: user.name,
      type: "recharge",
      rechargeAmount: amount,
      balanceBefore,
      balanceAfter,
      status: "Recharge completed",
      source: "web-admin",
    });

    res.json({
      message: "Recharge successful",
      balanceBefore,
      balanceAfter,
      user,
      transaction: tx,
    });
  } catch (e) {
    next(e);
  }
});

// =============================
// Transactions
// =============================
app.get("/api/transactions", async (req, res, next) => {
  try {
    const filter = {};

    if (req.query.uid) {
      filter.uid = normalizeUid(req.query.uid);
    }

    const transactions = await Transaction.find(filter)
      .sort({ createdAt: -1 })
      .limit(100);

    res.json(transactions);
  } catch (e) {
    next(e);
  }
});

// =============================
// Error Handler
// =============================
app.use((err, req, res, next) => {
  console.error("[ERROR]", err);
  res.status(500).json({
    error: err.message || "Server error",
  });
});

// =============================
// MongoDB + Server Start
// =============================
mongoose
  .connect(process.env.MONGO_URI, { dbName: "tangifuel" })
  .then(() => {
    console.log("Connected to MongoDB");

    app.listen(PORT, HOST, () => {
      console.log(`TangiFuel backend running on http://${HOST}:${PORT}`);
      console.log(`Local test: http://localhost:${PORT}/api/health`);
      console.log("Use your laptop Wi-Fi IPv4 address for ESP32.");
    });
  })
  .catch((err) => {
    console.error("MongoDB connection failed:", err.message);
    process.exit(1);
  });