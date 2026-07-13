// Shared command queue for fingerprint commands
let pendingCommands: any[] = []

export function addCommand(command: any) {
  pendingCommands.push(command)
  console.log('📝 Added command to queue:', command)
  console.log('📊 Queue size:', pendingCommands.length)
}

export function getCommands() {
  const commands = [...pendingCommands]
  pendingCommands = [] // Clear after getting
  console.log('📡 Retrieved commands from queue:', commands.length)
  return commands
}

export function getQueueSize() {
  return pendingCommands.length
}