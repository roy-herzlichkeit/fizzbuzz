import { Pool } from "pg";
import dotenv from "dotenv";

dotenv.config();

const pool = new Pool({
    connectionString: process.env.DATABASE_URL
});

pool.on('connect', () => {
    console.log("Database connection established");
});

export const query = (text, params) => pool.query(text, params);

export default {
  query,
};