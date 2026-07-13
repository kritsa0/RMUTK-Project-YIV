import User from '~/server/models/User'

export default defineEventHandler(async (event) => {
    try {
        const body = await readBody(event)

        if (!body.fingerprintId) {
            return {
                success: false,
                error: 'fingerprintId is required'
            }
        }

        const fingerprintId = parseInt(body.fingerprintId)

        // 2-digit ID structure: UserID = floor(ID / 10)
        // e.g., ID 11 -> User 1, ID 129 -> User 12
        const userId = Math.floor(fingerprintId / 10)
        const startId = userId * 10
        const endId = startId + 9 // Max 9 fingers (x0-x9 or x1-x9)

        // Find any user in this group to determine current status
        const groupUsers = await User.find({
            fingerprintId: { $gte: startId, $lte: endId }
        })

        if (groupUsers.length === 0) {
            return {
                success: false,
                error: 'User not found'
            }
        }

        // Determine Group Status
        const isCurrentlyOnline = groupUsers.some(u => u.isOnline)
        const newStatus = !isCurrentlyOnline

        // Update ALL users in the group
        const result = await User.updateMany(
            { fingerprintId: { $gte: startId, $lte: endId } },
            {
                $set: {
                    isOnline: newStatus,
                    lastAccess: new Date()
                }
            }
        )

        console.log(`🔄 User Group ${userId} (ID ${fingerprintId}) Check-${newStatus ? 'IN' : 'OUT'} - Updated ${result.modifiedCount} records`)

        return {
            success: true,
            data: {
                userId: userId,
                isOnline: newStatus,
                updatedCount: result.modifiedCount
            }
        }

    } catch (error: any) {
        return {
            success: false,
            error: error.message
        }
    }
})
