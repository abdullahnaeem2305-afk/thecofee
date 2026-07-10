# BrewMaster C++ Backend

This workspace includes the front-end `index.html` (and legacy `coffee_store_app.html`) plus a new C++ backend server in `coffee_backend.cpp`.

## What is included
- `coffee_backend.cpp`: A minimal REST-style backend server using plain sockets.
- In-memory data model for users, products, sales, and expenses.

> Note: Netlify is only for static hosting. The C++ backend cannot run on Netlify because Netlify does not support persistent TCP server processes. If you deploy this app to Netlify, it will only work in fallback/local mode using the built-in static data.
> 
> For full backend support, host `coffee_backend.cpp` separately on a server that can run a C++ process and point the frontend to that HTTPS-capable backend.
- API endpoints:
  - `GET /api/products`
  - `POST /api/products`
  - `PUT /api/products/{id}`
  - `DELETE /api/products/{id}`
  - `GET /api/sales`
  - `POST /api/sales`
  - `GET /api/expenses`
  - `GET /api/reports`
  - `POST /api/login`

## Compile and run
### On Windows with MinGW / g++
```bash
cd /d e:\coffee
g++ -std=c++17 coffee_backend.cpp -o coffee_backend.exe -lws2_32
coffee_backend.exe
```

### On Linux / WSL / macOS
```bash
cd /d e:\coffee
g++ -std=c++17 coffee_backend.cpp -o coffee_backend
./coffee_backend
```

## Example requests
```bash
curl http://localhost:8080/api/products
curl -X POST http://localhost:8080/api/login -H "Content-Type: application/json" -d "{\"username\":\"admin\",\"password\":\"admin123\",\"role\":\"admin\"}"
```

## Important note
The current HTML file is static and still uses in-browser state. To connect it to this backend, update the front-end JavaScript to call these API endpoints instead of manipulating the local `DB` object.
