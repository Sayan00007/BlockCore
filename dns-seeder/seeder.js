const dgram = require('dgram');
const dnsPacket = require('dns-packet');

const PORT = 5353; // Use 5353 to avoid requiring root/admin privileges in dev

// Hardcoded list of active testnet seed node IPs
const seedNodes = [
  '127.0.0.1',
  '192.168.1.100',
  '10.0.0.5'
];

const server = dgram.createSocket('udp4');

server.on('message', (msg, rinfo) => {
  try {
    const packet = dnsPacket.decode(msg);
    
    if (packet.type !== 'query' || !packet.questions || packet.questions.length === 0) {
      return;
    }

    const question = packet.questions[0];
    
    console.log(`[DNS] Received query for ${question.name} from ${rinfo.address}:${rinfo.port}`);

    // Check if the query is for our testnet domain (or any domain for test purposes)
    if (question.type === 'A') {
      const answers = seedNodes.map(ip => ({
        type: 'A',
        class: 'IN',
        name: question.name,
        ttl: 60, // 60 seconds
        data: ip
      }));

      const response = dnsPacket.encode({
        type: 'response',
        id: packet.id,
        flags: dnsPacket.AUTHORITATIVE_ANSWER,
        questions: packet.questions,
        answers: answers
      });

      server.send(response, 0, response.length, rinfo.port, rinfo.address, (err) => {
        if (err) {
          console.error(`[DNS] Failed to send response:`, err);
        } else {
          console.log(`[DNS] Responded with ${answers.length} A records`);
        }
      });
    }
  } catch (err) {
    console.error('[DNS] Error processing message:', err);
  }
});

server.on('listening', () => {
  const address = server.address();
  console.log(`[DNS] Seeder listening on ${address.address}:${address.port}`);
});

server.bind(PORT);
