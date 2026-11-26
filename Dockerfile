# Used by Render (or any Docker host): builds the C++ core, then runs the Node gateway.
FROM node:20-bookworm
RUN apt-get update && apt-get install -y --no-install-recommends g++ && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY package.json ./
RUN npm install --omit=dev
COPY . .
RUN sh build.sh
ENV NODE_ENV=production
CMD ["node", "server/index.js"]
