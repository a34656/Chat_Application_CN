# flask_bridge.py
from flask import Flask, request, jsonify, send_from_directory, session
import socket
import threading
import time
import sys
import uuid
from collections import defaultdict

app = Flask(__name__)
app.secret_key = 'chat-app-secret-key-12345'

# --- Configure connection to your C chat server ---
SERVER_HOST = "127.0.0.1"
SERVER_PORT = 8888

# Global variables for connection management
client_connections = {}
received_messages = defaultdict(list)
connection_lock = threading.Lock()

class ClientConnection:
    def __init__(self, session_id):
        self.session_id = session_id
        self.sock = None
        self.is_connected = False
        self.is_authenticated = False
        self.auth_in_progress = False
        self.current_auth_step = 0
        self.username = None
        self.pending_auth_data = None  # Store auth data for sequence
        
    def connect(self):
        """Connect to the C chat server"""
        try:
            if self.sock:
                self.sock.close()
            self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            self.sock.settimeout(5)
            self.sock.connect((SERVER_HOST, SERVER_PORT))
            self.is_connected = True
            self.is_authenticated = False
            self.auth_in_progress = False
            self.current_auth_step = 0
            print(f"✅ [{self.session_id[:8]}] Connected to chat server")
            return True
        except Exception as e:
            print(f"❌ [{self.session_id[:8]}] Connection failed: {e}")
            self.is_connected = False
            return False
    
    def ensure_connected(self):
        """Ensure we have an active connection to the server"""
        if not self.is_connected:
            return self.connect()
        return True
    
    def send_message(self, message):
        """Send message with reconnection handling"""
        max_retries = 3
        for attempt in range(max_retries):
            try:
                if self.ensure_connected():
                    print(f"📤 [{self.session_id[:8]}] Sending: {message}")
                    self.sock.sendall((message + "\n").encode())
                    return True
            except Exception as e:
                print(f"❌ [{self.session_id[:8]}] Send failed (attempt {attempt + 1}): {e}")
                self.is_connected = False
                time.sleep(1)
        return False
    
    def start_auth_sequence(self, command, username, password):
        """Start authentication sequence"""
        self.pending_auth_data = (command, username, password)
        self.auth_in_progress = True
        self.current_auth_step = 0
        
        # Send the command first
        if self.send_message(command):
            print(f"🔄 [{self.session_id[:8]}] Started auth sequence: {command}")
            return True
        return False
    
    def process_auth_step(self):
        """Process next step in authentication based on server prompts"""
        if not self.pending_auth_data or not self.auth_in_progress:
            return False
            
        command, username, password = self.pending_auth_data
        
        if self.current_auth_step == 1:  # Send username
            if self.send_message(username):
                print(f"🔄 [{self.session_id[:8]}] Sent username: {username}")
                self.current_auth_step = 2
                return True
        elif self.current_auth_step == 2:  # Send password
            if self.send_message(password):
                print(f"🔄 [{self.session_id[:8]}] Sent password")
                self.current_auth_step = 3
                # Clear pending data after sending password
                self.pending_auth_data = None
                return True
        return False
    
    def close(self):
        """Close the connection"""
        if self.sock:
            self.sock.close()
        self.is_connected = False

def get_client_connection(session_id):
    """Get or create client connection for session"""
    with connection_lock:
        if session_id not in client_connections:
            client_connections[session_id] = ClientConnection(session_id)
            threading.Thread(target=listen_to_server, args=(session_id,), daemon=True).start()
        return client_connections[session_id]

def listen_to_server(session_id):
    """Background thread: listens for messages from C server for a specific client."""
    client = client_connections[session_id]
    
    while session_id in client_connections:
        try:
            if not client.ensure_connected():
                time.sleep(2)
                continue
                
            data = client.sock.recv(2048).decode()
            if data:
                print(f"📨 [{session_id[:8]}] Server: {data.strip()}")
                received_messages[session_id].append(data.strip())
                
                # Handle authentication flow based on server prompts
                if "Enter command" in data:
                    client.current_auth_step = 0
                    client.auth_in_progress = True
                    print(f"🔄 [{session_id[:8]}] Server asked for command")
                    
                elif "Enter username" in data:
                    client.current_auth_step = 1
                    client.auth_in_progress = True
                    print(f"🔄 [{session_id[:8]}] Server asked for username")
                    # Process next auth step
                    client.process_auth_step()
                    
                elif "Enter password" in data:
                    client.current_auth_step = 2  
                    client.auth_in_progress = True
                    print(f"🔄 [{session_id[:8]}] Server asked for password")
                    # Process next auth step
                    client.process_auth_step()
                    
                elif "Login successful" in data or "SUCCESS" in data or "✅" in data:
                    client.is_authenticated = True
                    client.auth_in_progress = False
                    client.current_auth_step = 0
                    client.pending_auth_data = None
                    print(f"✅ [{session_id[:8]}] Authentication successful!")
                    
                elif "Registration successful" in data:
                    # After registration, we stay connected for immediate login
                    client.is_authenticated = False
                    client.auth_in_progress = False
                    client.current_auth_step = 0
                    client.pending_auth_data = None
                    print(f"✅ [{session_id[:8]}] Registration successful, ready for login")
                    
                elif "Login failed" in data or "❌" in data or "ERROR" in data:
                    client.is_authenticated = False
                    client.auth_in_progress = False
                    client.current_auth_step = 0
                    client.pending_auth_data = None
                    print(f"❌ [{session_id[:8]}] Authentication failed")
                    
                elif "has left" in data or "has disconnected" in data:
                    client.is_authenticated = False
                    
        except socket.timeout:
            continue
        except ConnectionResetError:
            print(f"🔌 [{session_id[:8]}] Connection reset by server")
            client.is_connected = False
        except Exception as e:
            print(f"❌ [{session_id[:8]}] Listen error: {e}")
            client.is_connected = False
            time.sleep(2)

@app.route('/')
def index():
    return send_from_directory('.', 'index.html')

@app.route('/session', methods=['GET'])
def create_session():
    """Create a new session and return session ID"""
    session_id = str(uuid.uuid4())
    # Initialize the connection for this session
    get_client_connection(session_id)
    return jsonify({'session_id': session_id})

@app.route('/auth', methods=['POST'])
def start_authentication():
    """Start authentication sequence"""
    data = request.get_json()
    command = data.get('command', '').upper()
    username = data.get('username', '')
    password = data.get('password', '')
    session_id = data.get('session_id', '')
    
    if not all([command, username, password, session_id]):
        return jsonify({'error': 'Missing authentication data'}), 400
    
    if command not in ['LOGIN', 'REGISTER']:
        return jsonify({'error': 'Invalid command. Use LOGIN or REGISTER'}), 400

    client = get_client_connection(session_id)
    
    if client.start_auth_sequence(command, username, password):
        return jsonify({'status': 'auth_started', 'message': 'Authentication sequence started'})
    else:
        return jsonify({'error': 'Failed to start authentication'}), 500

@app.route('/send', methods=['POST'])
def send_message():
    """Send regular chat message"""
    data = request.get_json()
    msg = data.get('message', '')
    session_id = data.get('session_id', '')
    
    if not msg:
        return jsonify({'error': 'empty message'}), 400
    if not session_id:
        return jsonify({'error': 'no session_id'}), 400

    client = get_client_connection(session_id)
    if client.send_message(msg):
        return jsonify({'status': 'sent', 'message': msg})
    else:
        return jsonify({'error': 'Failed to send message after retries'}), 500

@app.route('/receive', methods=['POST'])
def receive_message():
    """Return all unread messages for this client."""
    data = request.get_json()
    session_id = data.get('session_id', '')
    
    if not session_id:
        return jsonify({'messages': []})
    
    msgs = received_messages[session_id].copy()
    received_messages[session_id].clear()
    return jsonify({'messages': msgs})

@app.route('/status', methods=['POST'])
def connection_status():
    """Check connection status for this client"""
    data = request.get_json()
    session_id = data.get('session_id', '')
    
    if not session_id or session_id not in client_connections:
        return jsonify({
            'connected': False,
            'authenticated': False,
            'auth_in_progress': False,
            'current_auth_step': 0,
            'session_id': 'none'
        })
    
    client = client_connections[session_id]
    return jsonify({
        'connected': client.is_connected,
        'authenticated': client.is_authenticated,
        'auth_in_progress': client.auth_in_progress,
        'current_auth_step': client.current_auth_step,
        'session_id': session_id[:8]
    })

@app.route('/cleanup', methods=['POST'])
def cleanup():
    """Clean up client connection when browser closes"""
    data = request.get_json()
    session_id = data.get('session_id', '')
    
    if session_id and session_id in client_connections:
        with connection_lock:
            client_connections[session_id].close()
            del client_connections[session_id]
        if session_id in received_messages:
            del received_messages[session_id]
    return jsonify({'status': 'cleaned up'})

if __name__ == '__main__':
    # Get port from command line argument or use default
    if len(sys.argv) > 1:
        try:
            port = int(sys.argv[1])
        except ValueError:
            print("❌ Invalid port number. Using default port 5001")
            port = 5001
    else:
        port = 5001
    
    print(f"🚀 Starting Multi-Client Flask Bridge")
    print(f"📍 Connecting to C Server at {SERVER_HOST}:{SERVER_PORT}")
    print(f"🌐 Web interface available at http://localhost:{port}")
    print("⚠️  Each browser tab/window will have its own independent session")
    print("✅ Fixed authentication flow - will wait for server prompts")
    
    app.run(host='0.0.0.0', port=port, debug=True)