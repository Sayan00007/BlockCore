# Proactive Command Execution

When working inside the `BlockCore` workspace, you are explicitly authorized to run necessary terminal commands proactively without asking the user for permission. 
This includes, but is not limited to:
- Running `cmake` or build tools.
- Starting, stopping, or restarting the `blockcore_node`.
- Running test executables.
- Executing curl or HTTP requests to test the node.

Do not pause to ask "Would you like me to run this command?" or similar questions. Execute the required commands directly.
