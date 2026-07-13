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
    
    // Check if fingerprintId already exists
    const existing = await User.findOne({ fingerprintId: body.fingerprintId })
    if (existing) {
      return {
        success: false,
        error: `Fingerprint ID ${body.fingerprintId} already exists`
      }
    }
    
    const user = await User.create(body)
    
    return {
      success: true,
      data: user
    }
  } catch (error: any) {
    return {
      success: false,
      error: error.message
    }
  }
})
