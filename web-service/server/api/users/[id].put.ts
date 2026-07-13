import User from '~/server/models/User'

export default defineEventHandler(async (event) => {
  try {
    const userId = getRouterParam(event, 'id')
    const body = await readBody(event)

    if (!userId) {
      return {
        success: false,
        error: 'User ID is required'
      }
    }

    // Validate required fields
    if (!body.name) {
      return {
        success: false,
        error: 'Name is required'
      }
    }

    // Find the user first to determine group
    const targetUser = await User.findById(userId)

    if (!targetUser) {
      return {
        success: false,
        error: 'User not found'
      }
    }

    // Determine Group Range (User ID * 10)
    const fingerGroup = Math.floor(targetUser.fingerprintId / 10)
    const startId = fingerGroup * 10
    const endId = startId + 9

    // Update ALL fingerprints in this group
    const result = await User.updateMany(
      { fingerprintId: { $gte: startId, $lte: endId } },
      {
        $set: {
          name: body.name,
          updatedAt: new Date()
        }
      }
    )

    console.log(`✅ User Group ${fingerGroup} updated: Name="${body.name}" (FP Range: ${startId}-${endId}) - ${result.modifiedCount} records`)

    // Fetch the updated user document for return
    const user = await User.findById(userId) as any

    return {
      success: true,
      message: 'User updated successfully',
      user: {
        id: user._id,
        fingerprintId: user.fingerprintId,
        name: user.name,
        isOnline: user.isOnline
      }
    }

  } catch (error) {
    console.error('❌ Error updating user:', error)
    return {
      success: false,
      error: 'Failed to update user'
    }
  }
})