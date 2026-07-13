import User from '~/server/models/User'

export default defineEventHandler(async (event) => {
  try {
    const body = await readBody(event)
    
    // Validate required fields
    if (!body.fingerprintId || !body.name || !body.template) {
      return {
        success: false,
        error: 'fingerprintId, name, and template are required'
      }
    }
    
    // Check if user with same fingerprint ID already exists
    const existingUser = await User.findOne({ fingerprintId: body.fingerprintId })
    if (existingUser) {
      return {
        success: false,
        error: 'User with this fingerprint ID already exists'
      }
    }
    
    // Create new user with fingerprint data
    const user = new User({
      fingerprintId: body.fingerprintId,
      name: body.name,
      template: body.template,
      isActive: true,
      enrolledAt: new Date(),
      isOnline: false,
      lastAccess: null
    })
    
    await user.save()
    
    console.log(`✅ User enrolled: ${body.name} (ID: ${body.fingerprintId})`)
    
    return {
      success: true,
      message: 'User enrolled successfully',
      data: {
        id: user._id,
        fingerprintId: user.fingerprintId,
        name: user.name,
        isActive: user.isActive,
        isOnline: user.isOnline,
        enrolledAt: user.enrolledAt
      }
    }
    
  } catch (error) {
    console.error('❌ Error enrolling user:', error)
    
    if (error.code === 11000) {
      return {
        success: false,
        error: 'User with this fingerprint ID already exists'
      }
    }
    
    return {
      success: false,
      error: 'Failed to enroll user'
    }
  }
})