import mongoose from 'mongoose'

const userSchema = new mongoose.Schema({
  fingerprintId: {
    type: Number,
    required: true,
    unique: true,
    min: 0,
    max: 9999
  },
  name: {
    type: String,
    required: true
  },
  template: {
    type: String,
    required: false
  },
  isActive: {
    type: Boolean,
    default: true
  },
  enrolledAt: {
    type: Date,
    default: Date.now
  },
  isOnline: {
    type: Boolean,
    default: false
  },
  lastAccess: {
    type: Date,
    default: null
  }
}, {
  timestamps: true
})

export default mongoose.model('User', userSchema)
