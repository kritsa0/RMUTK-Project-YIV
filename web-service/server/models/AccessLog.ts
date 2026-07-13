import mongoose from 'mongoose'

const accessLogSchema = new mongoose.Schema({
  fingerprintId: {
    type: Number,
    required: true
  },
  userId: {
    type: mongoose.Schema.Types.ObjectId,
    ref: 'User',
    required: false
  },
  status: {
    type: String,
    enum: ['granted', 'denied', 'unknown'],
    required: true
  },
  confidence: {
    type: Number,
    required: false
  },
  deviceId: {
    type: String,
    required: false
  },
  timestamp: {
    type: Date,
    default: Date.now
  }
}, {
  timestamps: true
})

// Index for faster queries
accessLogSchema.index({ timestamp: -1 })
accessLogSchema.index({ fingerprintId: 1 })
accessLogSchema.index({ userId: 1 })

export default mongoose.model('AccessLog', accessLogSchema)
