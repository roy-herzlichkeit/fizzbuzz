import express from "express";
import cors from "cors";
import { router as getRoute } from "./routes/get.route.js";
import { router as postRoute } from "./routes/post.route.js"

const app = express();
const port = process.env.PORT || 3000;

app.use(express.urlencoded({ extended: true }));
app.use(express.json());
app.use(express.json({ type: 'application/vnd.api+json' }));
app.use(cors());
app.use('/api', getRoute);
app.use('/api', postRoute);

app.listen(port, () => {
    console.log("Salud from FizzBuzz at Port", port)
});