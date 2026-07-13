import User from '~/server/models/User'

export default defineEventHandler(async (event) => {
    try {
        const body = await readBody(event)

        // Validate
        if (!body.userId || !body.type) {
            return {
                success: false,
                error: 'Missing userId or type'
            }
        }

        const userId = parseInt(body.userId);
        const callType = body.type;

        // Convert Type to Meaning
        let reason = "Contact generic";
        if (callType === 'A') reason = "Submit work (ส่งงาน)";
        else if (callType === 'B') reason = "Consult (ปรึกษา)";
        else if (callType === 'C') reason = "Project (โครงงาน)";
        else if (callType === 'D') reason = "Other (อื่นๆ)";

        console.log(`📞 CALL RECEIVED: User ${userId} - Type ${callType} (${reason})`);

        // Find User Name (Optional)
        // Find ANY user in the group
        const startId = userId * 10;
        const endId = startId + 9;
        const user = await User.findOne({ fingerprintId: { $gte: startId, $lte: endId } });

        const userName = user ? user.name : `User ${userId}`;

        // CHECK ONLINE STATUS
        if (user && !user.isOnline) {
            console.log(`❌ Call Rejected: User ${userId} is OFFLINE`);
            return {
                success: false,
                error: 'User is Offline',
                message: 'Cannot call user who is offline'
            }
        }

        console.log(`👤 Caller Name: ${userName}`);

        // LINE Messaging API Integration
        const LINE_TOKEN = "MTWO6k9TZqOdNbBrXVTaPxa3BiuqzhxKXo/En5q5CIMhhq1+i+8hvvP+cDdhmzOpfUWRkahAA1vJzovMnr6jxhsHj9KS/Pmp0R8zNKUcAh3vksjW7TTl7ZhVTS5ZHADNZV6wEJRoTE9bcVg3iEnbWwdB04t89/1O/w1cDnyilFU=";
        const LINE_DESTINATION_ID = "C42ea900f42799070f2503a3b449d943a";

        const messageText = `📞 Incoming Call\n\nUser: ${userName} (ID: ${userId})\nReason: ${reason}`;

        try {
            await $fetch('https://api.line.me/v2/bot/message/push', {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json',
                    'Authorization': `Bearer ${LINE_TOKEN}`
                },
                body: {
                    to: LINE_DESTINATION_ID,
                    messages: [
                        {
                            type: 'text',
                            text: messageText
                        }
                    ]
                }
            });
            console.log('✅ LINE Notification Sent');
        } catch (lineError: any) {
            console.error('❌ Failed to send LINE notification:', lineError);
        }

        return {
            success: true,
            message: `Call received for User ${userId} (${reason})`
        }

    } catch (error: any) {
        console.error('❌ Call API Error:', error)
        return {
            success: false,
            error: error.message
        }
    }
})
