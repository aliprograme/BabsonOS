UDP protocol #define PROTO_UDP 17
------------------
first architecture
------------------
Application -> ICMP -> IPv4 -> Ethernet -> e1000

---------------------
now added new protocol
---------------------
Application
     │
     ├── ICMP
     ├── UDP   ← NEW
     │
     ▼
IPv4
     ▼
Ethernet
     ▼
e1000

----------------
packet layout 
----------------
Ethernet Frame
│
├── Ethernet Header (14)
│
├── IPv4 Header (20)
│
├── UDP Header (8)
│
└── Data
example "hello" will become
UDP Header
Data = hello

