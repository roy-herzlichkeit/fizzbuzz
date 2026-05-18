import db from "../config/database.js";

const hashString = (str, salt = 0) => {
    const p = 131n;
    const mod1 = 1000000007n;
    const mod2 = 1000000009n;

    let h1 = 0n;
    let h2 = 0n;
    let power1 = 1n;
    let power2 = 1n;

    const input = `${salt}:${str}`;

    for (let i = 0; i < input.length; i++) {
        const c = BigInt(input.charCodeAt(i) + 1);

        h1 = (h1 + c * power1) % mod1;
        h2 = (h2 + c * power2) % mod2;

        power1 = (power1 * p) % mod1;
        power2 = (power2 * p) % mod2;
    }

    return `${h1.toString(36)}${h2.toString(36)}`;
};

const service = async (url) => {
    if (!url || typeof url !== "string") {
        throw new Error("url is required");
    }

    const existingUrl = await db.query(
        "SELECT idx FROM resource_links WHERE url = $1 LIMIT 1",
        [url]
    );

    if (existingUrl.rows.length > 0) {
        return { id: existingUrl.rows[0].idx, reused: true };
    }

    let salt = 0;
    while (salt < 1000) {
        const id = hashString(url, salt);

        const taken = await db.query(
            "SELECT url FROM resource_links WHERE idx = $1 LIMIT 1",
            [id]
        );

        if (taken.rows.length === 0) {
            return { id, reused: false };
        }

        if (taken.rows[0].original_url === url) {
            return { id, reused: true };
        }

        salt++;
    }

    throw new Error("Could not generate a collision-free id");
};

export { service };