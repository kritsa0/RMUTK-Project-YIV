import mongoose from 'mongoose'

export default async () => {
  // Use environment variable directly instead of runtime config
  const mongodbUri = process.env.MONGODB_URI || 'mongodb://localhost:27017/fingerprint'
  
  // Debug: Log environment variables
  console.log('🔍 Debug Environment Variables:')
  console.log('NODE_ENV:', process.env.NODE_ENV)
  console.log('MONGODB_URI exists:', !!process.env.MONGODB_URI)
  console.log('MONGODB_URI (first 50 chars):', process.env.MONGODB_URI?.substring(0, 50))
  console.log('Using mongodbUri:', mongodbUri.substring(0, 50) + '...')
  
  try {
    // MongoDB connection options for production
    const options = {
      maxPoolSize: 10, // Maintain up to 10 socket connections
      serverSelectionTimeoutMS: 5000, // Keep trying to send operations for 5 seconds
      socketTimeoutMS: 45000, // Close sockets after 45 seconds of inactivity
      // Remove bufferMaxEntries as it's not supported in newer MongoDB driver
    }
    
    await mongoose.connect(mongodbUri, options)
    console.log('✅ MongoDB connected successfully')
    console.log(`📍 Environment: ${process.env.NODE_ENV || 'development'}`)
  } catch (error) {
    console.error('❌ MongoDB connection error:', error)
    // Don't exit process in production, let Render handle restarts
    if (process.env.NODE_ENV !== 'production') {
      process.exit(1)
    }
  }
}
