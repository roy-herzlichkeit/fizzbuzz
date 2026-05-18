import PromiseRouter from "express-promise-router";
import { postUrl } from "../controllers/post.controller.js";

const router = PromiseRouter();

router.post('/', postUrl);

export { router };