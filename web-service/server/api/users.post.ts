import User from '~/server/models/User'

export default defineEventHandler(async (event) => {
  try {
    const body = await readBody(event)
    
    // Validate required fields
    if (!body.fingerprintId || !body.name) {
      return {
        success: false,
        error: 'fingerprintId and name are required'
      }
    }
    
    // Check if user with this fingerprintId already exists
    const existingUser = await User.findOne({ fingerprintId: body.fingerprintId })
    
    if (existingUser) {
      return {
        success: false,
        error: 'User with this fingerprint ID already exists'
      }
    }
    
    // Create new user
    const user = new User({
      fingerprintId: body.fingerprintId,
      name: body.name,
      isOnline: false,
      enrolledAt: new Date(),
      lastAccess: null
    })
    
    await user.save()
    
    console.log(`✅ User created: ${body.name} (FP ID: ${body.fingerprintId})`)
    
    return {
      success: true,
      message: 'User created successfully',
      user: {
        id: user._id,
        fingerprintId: user.fingerprintId,
        name: user.name,
        isOnline: user.isOnline
      }
    }
    
  } catch (error) {
    console.error('❌ Error creating user:', error)
    
    // Handle duplicate key error
    if (error.code === 11000) {
      return {
        success: false,
        error: 'User with this fingerprint ID already exists'
      }
    }
    
    return {
      success: false,
      error: 'Failed to create user'
    }
  }
})