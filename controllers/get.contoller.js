import db from "../config/database.js";

const getUrl = async (req, res) => {
    const idx = req.params.id;
    const url = await db.query('SELECT * FROM resource_links WHERE idx = $1', [idx]);
    res.status(200).send(url.rows);
};

export { getUrl }