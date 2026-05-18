import db from "../config/database.js";
import { service } from "../services/service.js"

const postUrl = async (req, res) => {
    const { url } = req.body;
    const { id, reused} = await service(url);
    if (!reused) {
        const { rows } = await db.query(
            "INSERT INTO resource_links (idx, url) VALUES ($1, $2)",
            [id, url]
        );
    }

    res.status(201).send({
        message: "Url converted succesfully",
        body: {
            id: { id }
        },
    });
};

export { postUrl }