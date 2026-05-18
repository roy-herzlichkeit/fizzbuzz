# FizzBuzz C++ Port

The original JavaScript URL shortener remains in the repository as the behavioral reference. The C++ implementation mirrors the same request flow, hashing strategy, reuse behavior, collision handling, retrieval semantics, and now persists data in PostgreSQL.

## Build

Requirements:

- CMake 3.20 or newer
- A C++17 compiler
- PostgreSQL 16 or newer for runtime testing

Build the server and tests:

```bash
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build
```

## Test

```bash
ctest --test-dir build --output-on-failure
```

Set `TEST_DATABASE_URL` or `DATABASE_URL` before running the tests. The test suite truncates the `resource_links` table before each integration case.

Example local database startup with Docker:

```bash
docker run -d --name fizzbuzz-postgres \
	-e POSTGRES_USER=postgres \
	-e POSTGRES_HOST_AUTH_METHOD=trust \
	-e POSTGRES_DB=fizzbuzz \
	-p 5432:5432 \
	-v fizzbuzz_pgdata:/var/lib/postgresql/data \
	postgres:16-alpine
```

Then run:

```powershell
$env:DATABASE_URL = 'postgres://postgres@localhost:5432/fizzbuzz'
$env:TEST_DATABASE_URL = 'postgres://postgres@localhost:5432/fizzbuzz'
ctest --test-dir build --output-on-failure -C Debug
```

If you configure with a multi-config generator such as Visual Studio, use `ctest --test-dir build -C Debug --output-on-failure`.

## Run

```powershell
$env:DATABASE_URL = 'postgres://postgres@localhost:5432/fizzbuzz'
$env:PORT = '3000'
build\Debug\fizzbuzz_server.exe
```

If `DATABASE_URL` is not set, the server defaults to `postgres://postgres@localhost:5432/fizzbuzz`.

## Schema

The server creates the `resource_links` table automatically on startup if it does not already exist. The table stores the generated short id, the original URL, and a timestamp. 

## Persistence Check

To verify persistence across restarts:

1. Start PostgreSQL with a named volume.
2. Run the server and create a short URL.
3. Stop the server, restart it, and request the same short id again.
4. Query the database or call `GET /api/:id` to confirm the record still exists.

## Dependency changes

- Removed the Node runtime dependency chain for the executable path (`express`, `pg`, `cors`, `express-promise-router`, `dotenv`).
- The C++ port uses only the standard library, the platform socket API, and PostgreSQL over TCP.
- Persistence is now backed by PostgreSQL and no longer uses local files or in-memory storage.